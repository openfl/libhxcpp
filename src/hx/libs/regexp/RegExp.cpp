#include <hxcpp.h>
#include <string.h>

#include <cstdlib>
#include <limits>
#include <memory>

#define PCRE2_STATIC
#define PCRE2_CODE_UNIT_WIDTH 0

#include <pcre2.h>

#define PCRE(o)      ((pcredata*)o.mPtr)

// The native memory an expression's compiled patterns hold, so the collector
// can count it towards collection pressure. A pattern keeps the allocator of
// the context it was compiled with, and its match data, with the frames a
// match leaves in it, takes the pattern's.
struct RegexpMemory
{
   size_t live;
   size_t reported;

   RegexpMemory() : live(0), reported(0) { }

   static void *alloc(size_t inBytes, void *inMemory)
   {
      if (inBytes > std::numeric_limits<size_t>::max() - sizeof(size_t)*2)
         return 0;
      // Two words before the data keep malloc's alignment
      size_t *block = static_cast<size_t *>(std::malloc(inBytes + sizeof(size_t)*2));
      if (!block)
         return 0;
      block[0] = inBytes;
      static_cast<RegexpMemory *>(inMemory)->live += inBytes;
      return block + 2;
   }

   static void free(void *inData, void *inMemory)
   {
      if (!inData)
         return;
      size_t *block = static_cast<size_t *>(inData) - 2;
      static_cast<RegexpMemory *>(inMemory)->live -= block[0];
      std::free(block);
   }

   // Outside PCRE2 only: growth can start a collection
   void report()
   {
      size_t now = live;
      if (now > reported)
         hx::GCChangeManagedMemory(static_cast<int>(now - reported), "regexp");
      else if (now < reported)
         hx::GCReleaseManagedMemory(reported - now);
      reported = now;
   }

   // Safe in a finalizer
   void release()
   {
      hx::GCReleaseManagedMemory(reported);
      reported = 0;
   }
};

// The PCRE2 JIT is opt-in (-D HXCPP_PCRE_JIT, see Build.xml).  Jitted code
// runs on a small fixed stack, so a long subject can fail with
// PCRE2_ERROR_JIT_STACKLIMIT where the interpreter succeeds; such a match is
// run again by the interpreter, so turning the JIT on never changes a result.
template<typename CODE>
static inline void regexp_jit_compile(CODE *inCode, int (*inCompile)(CODE *, uint32_t),
                                      int (*inInfo)(const CODE *, uint32_t, void *), RegexpMemory *inMemory)
{
   #ifdef HXCPP_PCRE_JIT
   // Best effort - matching falls back to the interpreter when jit
   // compilation is unavailable or fails
   if (inCompile(inCode, PCRE2_JIT_COMPLETE)==0)
   {
      // The machine code comes from the JIT's own executable allocator, not
      // the pattern's, and lives as long as the pattern
      size_t size = 0;
      inInfo(inCode, PCRE2_INFO_JITSIZE, &size);
      inMemory->live += size;
   }
   #endif
}

// Compiles with an allocator that counts the pattern's memory in inMemory
static pcre2_code_8 *regexp_compile_8(RegexpMemory *inMemory, PCRE2_SPTR8 inPattern, size_t inLength,
                                      uint32_t inFlags, int *outError, size_t *outOffset)
{
   pcre2_code_8 *code = 0;
   pcre2_general_context_8 *general = pcre2_general_context_create_8(RegexpMemory::alloc, RegexpMemory::free, inMemory);
   pcre2_compile_context_8 *context = general ? pcre2_compile_context_create_8(general) : 0;
   if (context)
      code = pcre2_compile_8(inPattern, inLength, inFlags, outError, outOffset, context);
   else
   {
      *outError = PCRE2_ERROR_NOMEMORY;
      *outOffset = 0;
   }
   pcre2_compile_context_free_8(context);
   pcre2_general_context_free_8(general);
   if (code)
      regexp_jit_compile(code, pcre2_jit_compile_8, pcre2_pattern_info_8, inMemory);
   return code;
}

#ifdef HX_SMART_STRINGS
static pcre2_code_16 *regexp_compile_16(RegexpMemory *inMemory, PCRE2_SPTR16 inPattern, size_t inLength,
                                        uint32_t inFlags, int *outError, size_t *outOffset)
{
   pcre2_code_16 *code = 0;
   pcre2_general_context_16 *general = pcre2_general_context_create_16(RegexpMemory::alloc, RegexpMemory::free, inMemory);
   pcre2_compile_context_16 *context = general ? pcre2_compile_context_create_16(general) : 0;
   if (context)
      code = pcre2_compile_16(inPattern, inLength, inFlags, outError, outOffset, context);
   else
   {
      *outError = PCRE2_ERROR_NOMEMORY;
      *outOffset = 0;
   }
   pcre2_compile_context_free_16(context);
   pcre2_general_context_free_16(general);
   if (code)
      regexp_jit_compile(code, pcre2_jit_compile_16, pcre2_pattern_info_16, inMemory);
   return code;
}
#endif

static inline bool regexp_retry_without_jit(int inResult)
{
   #ifdef HXCPP_PCRE_JIT
   return inResult==PCRE2_ERROR_JIT_STACKLIMIT;
   #else
   return false;
   #endif
}

// A match over a span this long or longer runs in a GC-free zone, so that a
// collection another thread asks for does not wait for it to finish, which for
// a long subject added the whole match to every thread's pause (libhxcpp
// #330). Entering the zone costs about as much as a match over a few dozen
// characters, so shorter spans match as before.
static const int REGEXP_FREE_ZONE_SPAN = 1024;

// The subject and the expression object stay alive while the collector runs
// beside the match through these copies in this frame, which it scans
// conservatively, and under HXCPP_GC_MOVING stay where they are. The match
// data and the compiled code are malloc'd and owned by the expression.
template<typename MATCH>
static int regexp_match_span(int inSpan, const void *inSubject, const void *inOwner, MATCH inMatch)
{
   if (inSpan<REGEXP_FREE_ZONE_SPAN)
      return inMatch();
   const void * volatile subject = inSubject;
   const void * volatile owner = inOwner;
   int result;
   {
      hx::AutoGCFreeZone zone;
      result = inMatch();
   }
   (void)subject;
   (void)owner;
   return result;
}

static void regexp_compilation_error(String pattern, int error_code, size_t error_offset) {
   PCRE2_UCHAR8 error_buffer[128];
   pcre2_get_error_message_8(error_code, error_buffer, sizeof(error_buffer));
   hx::Throw(HX_CSTRING("Regexp compilation error : ") + String((const char*)error_buffer) + HX_CSTRING(" in ") + pattern);
}

struct pcredata : public hx::Object
{
   HX_IS_INSTANCE_OF enum { _hx_ClassId = hx::clsIdPcreData };

   pcre2_code_8   *rUtf8;
   #ifdef HX_SMART_STRINGS
   pcre2_code_16   *rUtf16;
   #endif

   int n_groups;
   pcre2_match_data_8* match_data8;
   #ifdef HX_SMART_STRINGS
   pcre2_match_data_16* match_data16;
   #endif

   unsigned int flags;
   // Counts the native memory of both widths' patterns and match data
   RegexpMemory *memory;
   String string;
   String expr;

   // What a subject that is not all ASCII is matched as: utf16, or without
   // smart strings the utf8 a String holds then. The stand-in is one unit
   // for a unit that is not part of a whole character, so that the copy it
   // goes in keeps its length: U+FFFD takes three bytes in utf8, so there it
   // is SUB, the control character ASCII has for this. Neither is a letter,
   // a digit or a space.
   #ifdef HX_SMART_STRINGS
   typedef char16_t SubjectUnit;
   static const SubjectUnit STAND_IN = 0xfffd;

   static const SubjectUnit *units(const String &inString) { return inString.raw_wptr(); }
   static SubjectUnit *allocUnits(int inLength) { return String::allocChar16Ptr(inLength); }
   static String unitsString(const SubjectUnit *inUnits, int inLength) { return String(inUnits, inLength); }

   // Whether a unit of valid text is in a character that began before it
   static bool continues(SubjectUnit inUnit) { return inUnit>=0xdc00 && inUnit<=0xdfff; }

   // The units of the character at the start of inUnits, or 0 if it is not one
   static int characterLength(const SubjectUnit *inUnits, int inLength)
   {
      SubjectUnit c = inUnits[0];
      if (c<0xd800 || c>0xdfff)
         return 1;
      return c<=0xdbff && inLength>1 && continues(inUnits[1]) ? 2 : 0;
   }
   #else
   typedef unsigned char SubjectUnit;
   static const SubjectUnit STAND_IN = 0x1a;

   static const SubjectUnit *units(const String &inString) { return (const SubjectUnit *)inString.raw_ptr(); }
   static SubjectUnit *allocUnits(int inLength) { return (SubjectUnit *)hx::NewString(inLength); }
   static String unitsString(const SubjectUnit *inUnits, int inLength) { return String((const char *)inUnits, inLength); }

   static bool continues(SubjectUnit inUnit) { return (inUnit & 0xc0)==0x80; }

   static int characterLength(const SubjectUnit *inUnits, int inLength)
   {
      SubjectUnit c = inUnits[0];
      if (c<0x80)
         return 1;
      int length = c>=0xc2 && c<=0xdf ? 2 : c>=0xe0 && c<=0xef ? 3 : c>=0xf0 && c<=0xf4 ? 4 : 0;
      if (length==0 || length>inLength)
         return 0;
      for(int i=1;i<length;i++)
         if (!continues(inUnits[i]))
            return 0;
      // Longer than it need be, a surrogate, or past U+10FFFF
      SubjectUnit next = inUnits[1];
      if ((c==0xe0 && next<0xa0) || (c==0xed && next>0x9f) || (c==0xf0 && next<0x90) || (c==0xf4 && next>0x8f))
         return 0;
      return length;
   }
   #endif

   // The last subject, and the same text as valid utf16 or utf8.  Haxe
   // strings may hold lone surrogates, or any bytes without smart strings,
   // which pcre2 must not be given with PCRE2_NO_UTF_CHECK, but letting it
   // check made global matching quadratic: every call checks from its start
   // position to the end.  So each subject is checked here once.  A valid one
   // is matched as it is; another through a copy with STAND_IN in place of
   // each bad unit, which has the same length, so the match positions apply
   // to the original.  Holding the subject keeps its buffer from being reused
   // while it is remembered.
   String checkedSubject;
   String safeSubject;

   static SubjectUnit *copyUnits(const String &inString)
   {
      SubjectUnit *copy = allocUnits(inString.length);
      // Read the source after the allocation, which may have moved it
      memcpy(copy, units(inString), inString.length*sizeof(SubjectUnit));
      return copy;
   }

   void setSafeSubject(const String &inString)
   {
      safeSubject = inString;
      HX_OBJ_WB_GET(this, safeSubject.raw_ref());
   }

   void checkSubject(const String &inString)
   {
      if (inString.raw_ptr()==checkedSubject.raw_ptr() && inString.length==checkedSubject.length)
         return;

      int len = inString.length;
      const SubjectUnit *w = units(inString);
      int bad = 0;
      while(bad<len)
      {
         int n = characterLength(w+bad, len-bad);
         if (!n)
            break;
         bad += n;
      }

      checkedSubject = inString;
      HX_OBJ_WB_GET(this, checkedSubject.raw_ref());
      if (bad>=len)
      {
         setSafeSubject(inString);
         return;
      }
      SubjectUnit *copy = copyUnits(inString);
      for(int i=bad;i<len;)
      {
         int n = characterLength(copy+i, len-i);
         if (n)
            i += n;
         else
            copy[i++] = STAND_IN;
      }
      setSafeSubject(unitsString(copy, len));
   }

   // A match over part of a subject whose start or end is inside a character,
   // a surrogate pair or without smart strings a utf8 sequence, as EReg's
   // split, replace and map ask for when they step one unit past an empty
   // match. The subject is valid as a whole, but pcre2 with
   // PCRE2_NO_UTF_CHECK steps over whole characters: backtracking went back
   // past the start, and the JIT read past the end. A part the span cuts off
   // is not a character there, so its units are matched as checkSubject has
   // bad ones matched, as STAND_IN. That keeps each position the caller can
   // ask for, where moving the start to the next character would lose the
   // match at this one. The units are changed in a copy, made once for a
   // subject and put back after the match, so stepping through a long subject
   // does not copy it each time.
   struct CutCharacters
   {
      SubjectUnit *start;
      SubjectUnit *end;
      int startCount;
      int endCount;
      SubjectUnit startUnits[4];
      SubjectUnit endUnits[4];

      CutCharacters(pcredata *inData, int inPos, int inEnd) : start(0), end(0), startCount(0), endCount(0)
      {
         // All of the character at the start: a lookbehind sees what is before
         if (cuts(inData, inPos))
            replace(inData, inPos, true, start, startCount, startUnits);
         // At the end only what is before it, as nothing looks at the rest.
         // If it is the same character there is nothing left to cut
         if (cuts(inData, inEnd))
            replace(inData, inEnd, false, end, endCount, endUnits);
      }

      // In valid text a unit that continues a character has its start before it
      static bool cuts(pcredata *inData, int inPos)
      {
         return inPos>0 && inPos<inData->safeSubject.length && continues(units(inData->safeSubject)[inPos]);
      }

      static void replace(pcredata *inData, int inPos, bool inWhole, SubjectUnit *&outAt, int &outCount, SubjectUnit *outUnits)
      {
         if (inData->safeSubject.raw_ptr()==inData->checkedSubject.raw_ptr())
         {
            SubjectUnit *copy = copyUnits(inData->checkedSubject);
            inData->setSafeSubject(unitsString(copy, inData->checkedSubject.length));
         }
         SubjectUnit *own = const_cast<SubjectUnit *>(units(inData->safeSubject));
         int first = inPos-1;
         while(first>0 && continues(own[first]))
            first--;
         outAt = own + first;
         outCount = inWhole ? characterLength(outAt, inData->safeSubject.length-first) : inPos-first;
         for(int i=0;i<outCount;i++)
         {
            outUnits[i] = outAt[i];
            outAt[i] = STAND_IN;
         }
      }

      void restore()
      {
         for(int i=0;i<endCount;i++)
            end[i] = endUnits[i];
         for(int i=0;i<startCount;i++)
            start[i] = startUnits[i];
      }
   };

   // After a failed match nothing reads the subject, but the cache kept it,
   // and its sanitized copy, for as long as the regex lived. Up to 1 MiB is
   // kept, so a failed matchSub between others on the same subject need not
   // check it again; a larger one is let go.
   void releaseLargeSubject()
   {
      size_t bytes = (size_t)checkedSubject.length * sizeof(SubjectUnit);
      if (safeSubject.raw_ptr() != checkedSubject.raw_ptr())
         bytes *= 2;
      if (bytes > 1024 * 1024)
      {
         checkedSubject = String();
         safeSubject = String();
      }
   }

   void create8(pcre2_code_8 *inR, RegexpMemory *inMemory, String inExpr, int inFlags)
   {
      memory = inMemory;
      rUtf8 = inR;
      #ifdef HX_SMART_STRINGS
      rUtf16 = 0;
      #endif
      expr = inExpr;
      HX_OBJ_WB_GET(this, expr.raw_ref());
      flags = inFlags;

      n_groups = 0;
      pcre2_pattern_info_8(rUtf8,PCRE2_INFO_CAPTURECOUNT,&n_groups);
      n_groups++;
      match_data8 = pcre2_match_data_create_from_pattern_8(rUtf8, NULL);
      #ifdef HX_SMART_STRINGS
      match_data16 = 0;
      #endif

      _hx_set_finalizer(this, finalize);
      memory->report();
   }

   #ifdef HX_SMART_STRINGS
   void create16(pcre2_code_16 *inR, RegexpMemory *inMemory, String inExpr, int inFlags)
   {
      memory = inMemory;
      rUtf8 = 0;
      rUtf16 = inR;
      expr = inExpr;
      HX_OBJ_WB_GET(this, expr.raw_ref());
      flags = inFlags;

      n_groups = 0;
      pcre2_pattern_info_16(rUtf16,PCRE2_INFO_CAPTURECOUNT,&n_groups);
      n_groups++;
      match_data8 = 0;
      match_data16 = pcre2_match_data_create_from_pattern_16(rUtf16, NULL);

      _hx_set_finalizer(this, finalize);
      memory->report();
   }
   #endif

   // A negative pcre2_match result is only "no match" for NOMATCH itself -
   // the other codes (match limit exceeded, invalid utf, ...) are genuine
   // errors and silently treating them as no-match returns wrong answers
   static bool checkMatch(int n)
   {
      if (n>=0)
         return true;
      if (n==PCRE2_ERROR_NOMATCH)
         return false;
      hx::Throw( HX_CSTRING("Regexp match error ") + String(n) );
      return false;
   }

   // \K in a group that a lookaround calls, as in (?=ab(?1))a|(\K), can put
   // the start of the match after its end or before where the search began,
   // which gave a negative length and could send EReg.split backwards
   static void boundStart(size_t *ioMatches, size_t inPos)
   {
      if (ioMatches[0]>ioMatches[1])
         ioMatches[0] = ioMatches[1];
      if (ioMatches[0]<inPos)
         ioMatches[0] = inPos;
   }

   bool run(String string,int pos,int len)
   {
      #ifdef HX_SMART_STRINGS
      if (string.isUTF16Encoded())
      {
         if (!rUtf16)
         {
            int error_code;
            size_t error_offset;
            hx::strbuf buf;
            int utf16Length = 0;
            PCRE2_SPTR16 utf16 = (PCRE2_SPTR16)expr.wc_str(&buf, &utf16Length);
            rUtf16 = regexp_compile_16(memory,utf16,utf16Length,flags,&error_code,&error_offset);
            if (!rUtf16) {
               regexp_compilation_error(expr,error_code,error_offset);
            }
            match_data16 = pcre2_match_data_create_from_pattern_16(rUtf16, NULL);
         }

         // Valid utf16 (see checkSubject and CutCharacters), so
         // PCRE2_NO_UTF_CHECK is safe
         checkSubject(string);
         CutCharacters cut(this, pos, pos+len);
         PCRE2_SPTR16 subject = (PCRE2_SPTR16)safeSubject.raw_wptr();
         pcre2_code_16 *code = rUtf16;
         pcre2_match_data_16 *data = match_data16;
         int n = regexp_match_span(len, subject, this, [=]() {
            int n = pcre2_match_16(code,subject,pos+len,pos,PCRE2_NO_UTF_CHECK,data,NULL);
            if (regexp_retry_without_jit(n))
               n = pcre2_match_16(code,subject,pos+len,pos,PCRE2_NO_UTF_CHECK|PCRE2_NO_JIT,data,NULL);
            return n;
         });
         cut.restore();
         if (n>0)
            boundStart(pcre2_get_ovector_pointer_16(data), pos);
         // The compilation above, and the frames the match keeps in its data
         memory->report();
         return checkMatch(n);
      }

      if (!rUtf8)
      {
         int error_code;
         size_t error_offset;
         int utf8Length = 0;
         PCRE2_SPTR8 utf8 = (PCRE2_SPTR8)expr.utf8_str(NULL, true, &utf8Length);
         rUtf8 = regexp_compile_8(memory, utf8, utf8Length, flags, &error_code, &error_offset);
         if (!rUtf8) {
            regexp_compilation_error(expr,error_code,error_offset);
         }
         match_data8 = pcre2_match_data_create_from_pattern_8(rUtf8, NULL);
      }

      // The remembered UTF-16 subject belongs to an earlier match
      if (checkedSubject.raw_ptr())
      {
         checkedSubject = String();
         safeSubject = String();
      }
      // An 8-bit smart string is ASCII, so PCRE2_NO_UTF_CHECK is safe
      PCRE2_SPTR8 subject = (PCRE2_SPTR8)string.utf8_str();
      #else
      // Valid utf8, as for utf16 above
      checkSubject(string);
      CutCharacters cut(this, pos, pos+len);
      PCRE2_SPTR8 subject = units(safeSubject);
      #endif
      pcre2_code_8 *code = rUtf8;
      pcre2_match_data_8 *data = match_data8;
      int n = regexp_match_span(len, subject, this, [=]() {
         int n = pcre2_match_8(code,subject,pos+len,pos,PCRE2_NO_UTF_CHECK,data,NULL);
         if (regexp_retry_without_jit(n))
            n = pcre2_match_8(code,subject,pos+len,pos,PCRE2_NO_UTF_CHECK|PCRE2_NO_JIT,data,NULL);
         return n;
      });
      #ifndef HX_SMART_STRINGS
      cut.restore();
      #endif
      if (n>0)
         boundStart(pcre2_get_ovector_pointer_8(data), pos);
      memory->report();
      return checkMatch(n);
   }

   size_t* get_matches() {
      #ifdef HX_SMART_STRINGS
      if (string.isUTF16Encoded()) {
         return pcre2_get_ovector_pointer_16(match_data16);
      }
      #endif
      return pcre2_get_ovector_pointer_8(match_data8);
   }

   void destroy()
   {
      pcre2_code_free_8( rUtf8 );
      pcre2_match_data_free_8( match_data8 );

      #ifdef HX_SMART_STRINGS
      pcre2_code_free_16( rUtf16 );
      pcre2_match_data_free_16( match_data16 );
      #endif

      // After the patterns: freeing them goes through it
      memory->release();
      delete memory;
   }

   void __Mark(hx::MarkContext *__inCtx) HXCPP_OVERRIDE
   {
      HX_MARK_MEMBER(string);
      HX_MARK_MEMBER(expr);
      HX_MARK_MEMBER(checkedSubject);
      HX_MARK_MEMBER(safeSubject);
   }
   #ifdef HXCPP_VISIT_ALLOCS
   void __Visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE
   {
      HX_VISIT_MEMBER(string);
      HX_VISIT_MEMBER(expr);
      HX_VISIT_MEMBER(checkedSubject);
      HX_VISIT_MEMBER(safeSubject);
   }
   #endif

   static void finalize(Dynamic obj)
   {
      ((pcredata *)(obj.mPtr))->destroy();
   }

   String toString() HXCPP_OVERRIDE { return expr; }
};


/**
   regexp_new_options : reg:string -> options:string -> 'regexp
   <doc>Build a new regexpr with the following options :
   <ul>
      <li>i : case insensitive matching</li>
      <li>s : . match anything including newlines</li>
      <li>m : treat the input as a multiline string</li>
      <li>u : run in utf8 mode</li>
      <li>g : turn off greedy behavior</li>
   </ul>
   </doc>
**/

Dynamic _hx_regexp_new_options(String s, String opt)
{
   hx::strbuf buf;
   const char *o = opt.utf8_str(&buf);
   int options = PCRE2_UCP | PCRE2_UTF;
   while( *o )
   {
      switch( *o++ )
      {
      case 'i':
         options |= PCRE2_CASELESS;
         break;
      case 's':
         options |= PCRE2_DOTALL;
         break;
      case 'm':
         options |= PCRE2_MULTILINE;
         break;
      case 'g':
         options |= PCRE2_UNGREEDY;
         break;
      case 'u':
         break;
      default:
         hx::Throw( HX_CSTRING("Regexp unknown modifier : ") + String::fromCharCode(o[-1]) );
         break;
      }
   }

   auto memory = std::unique_ptr<RegexpMemory>(new RegexpMemory());
   #ifdef HX_SMART_STRINGS
   if (s.isUTF16Encoded())
   {
      int error_code;
      size_t error_offset;
      pcre2_code_16 *p = regexp_compile_16(memory.get(),(PCRE2_SPTR16)s.raw_wptr(),s.length,options,&error_code,&error_offset);
      if( !p ) {
         regexp_compilation_error(s,error_code,error_offset);
      }
      pcredata *pdata = new pcredata;
      pdata->create16(p,memory.release(),s,options);
      return pdata;
   }
   else
   #endif
   {
      int error_code = 0;
      size_t error_offset;
      pcre2_code_8 *p =  regexp_compile_8(memory.get(),(PCRE2_SPTR8)s.utf8_str(),s.length,options,&error_code,&error_offset);
      if( !p ) {
         regexp_compilation_error(s,error_code,error_offset);
      }
      pcredata *pdata = new pcredata;
      pdata->create8(p,memory.release(),s,options);
      return pdata;
   }
}

bool _hx_regexp_match(Dynamic handle, String string, int pos, int len)
{
   // Overflow-safe bounds - pos+len can wrap for huge len
   if( pos < 0 || len < 0 || pos > string.length || len > string.length - pos )
      return false;

   pcredata *d = PCRE(handle);

   if( d->run(string,pos,len) )
   {
      d->string = string;
      HX_OBJ_WB_GET(d, d->string.raw_ref());
      return true;
   }
   else
   {
      d->string = String();
      d->releaseLargeSubject();
      return false;
   }
}

String _hx_regexp_matched(Dynamic handle, int m)
{
   pcredata *d = PCRE(handle);

   if( m < 0 || m >= d->n_groups || !d->string.raw_ptr() )
      hx::Throw( HX_CSTRING("regexp_matched - no valid match"));

   size_t* matches = d->get_matches();
   int start = matches[m*2];
   int len = matches[m*2+1] - start;
   if( start == -1 )
      return String();
   return d->string.substr(start, len);
}

/**
   regexp_matched_pos : 'regexp -> n:int -> { pos => int, len => int }
   <doc>Return the [n]th matched block position by the regexp. If [n] is 0 then
   return the whole matched substring position</doc>
**/
Dynamic _hx_regexp_matched_pos(Dynamic handle, int m)
{
   pcredata *d = PCRE(handle);
   if (m < 0 || m >= d->n_groups || !d->string.raw_ptr())
      return null();

   size_t* matches = d->get_matches();
   int start = matches[m*2];
   int len = matches[m*2+1] - start;

   return hx::Anon_obj::Create(2)
            ->setFixed(0,HX_("len",d5,4b,52,00),len)
            ->setFixed(1,HX_("pos",94,5d,55,00),start);
}

/**
   regexp_matched_num : 'regexp -> int
   <doc>Return the total number of matched groups, or -1 if the regexp has not
   been matched yet</doc>
**/
int _hx_regexp_matched_num(Dynamic handle)
{
   pcredata *d = PCRE(handle);

   if( !d->string.raw_ptr() )
      return -1;
   else
      return d->n_groups;
}


