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

   #ifdef HX_SMART_STRINGS
   // The last utf16 subject, and the same text as valid utf16.  Haxe strings
   // may hold lone surrogates, which pcre2 must not be given with
   // PCRE2_NO_UTF_CHECK, but letting it check made global matching
   // quadratic: every call checks from its start position to the end.  So
   // each subject is checked here once.  A valid one is matched as it is;
   // one with lone surrogates through a copy with U+FFFD in their place,
   // which has the same length, so the match positions apply to the
   // original.  Holding the subject keeps its buffer from being reused
   // while it is remembered.
   String checkedSubject;
   String safeSubject;

   static char16_t *copyUtf16(const String &inString)
   {
      char16_t *copy = String::allocChar16Ptr(inString.length);
      // Read the source after the allocation, which may have moved it
      memcpy(copy, inString.raw_wptr(), inString.length*sizeof(char16_t));
      return copy;
   }

   void utf16Subject(const String &inString)
   {
      if (inString.raw_wptr()!=checkedSubject.raw_wptr() || inString.length!=checkedSubject.length)
      {
         int len = inString.length;
         int bad = -1;
         const char16_t *w = inString.raw_wptr();
         for(int i=0;i<len && bad<0;i++)
         {
            char16_t c = w[i];
            if (c>=0xd800 && c<=0xdbff && i+1<len && w[i+1]>=0xdc00 && w[i+1]<=0xdfff)
               i++;
            else if (c>=0xd800 && c<=0xdfff)
               bad = i;
         }

         checkedSubject = inString;
         HX_OBJ_WB_GET(this, checkedSubject.raw_ref());
         if (bad<0)
            safeSubject = inString;
         else
         {
            char16_t *copy = copyUtf16(inString);
            for(int i=bad;i<len;i++)
            {
               char16_t c = copy[i];
               if (c>=0xd800 && c<=0xdbff && i+1<len && copy[i+1]>=0xdc00 && copy[i+1]<=0xdfff)
                  i++;
               else if (c>=0xd800 && c<=0xdfff)
                  copy[i] = 0xfffd;
            }
            safeSubject = String(copy, len);
         }
         HX_OBJ_WB_GET(this, safeSubject.raw_ref());
      }
   }

   // Whether inPos is between the two halves of a surrogate pair. In valid
   // utf16 a low surrogate always follows its high one.
   static bool splitsPair(const char16_t *inSubject, int inLength, int inPos)
   {
      return inPos>0 && inPos<inLength && inSubject[inPos]>=0xdc00 && inSubject[inPos]<=0xdfff;
   }

   // A match over part of a subject whose start or end is inside a surrogate
   // pair, as EReg's split, replace and map ask for when they step one unit
   // past an empty match. The subject is valid as a whole, but pcre2 with
   // PCRE2_NO_UTF_CHECK steps over whole pairs: backtracking went back past
   // the start, and the JIT read past the end. A half the span cuts off is a
   // lone surrogate there, so it is matched as utf16Subject has one matched,
   // as U+FFFD. That keeps each position the caller can ask for, where moving
   // the start to the next character would lose the match at this one. The
   // units are changed in a copy, made once for a subject and put back after
   // the match, so stepping through a long subject does not copy it each time.
   struct CutPairs
   {
      char16_t *start;
      char16_t *end;
      char16_t before, after, last;

      CutPairs(pcredata *inData, int inPos, int inEnd) : start(0), end(0), before(0), after(0), last(0)
      {
         int length = inData->safeSubject.length;
         const char16_t *w = inData->safeSubject.raw_wptr();
         bool cutStart = splitsPair(w, length, inPos);
         bool cutEnd = inEnd>inPos && splitsPair(w, length, inEnd);
         if (!cutStart && !cutEnd)
            return;
         if (inData->safeSubject.raw_ptr()==inData->checkedSubject.raw_ptr())
         {
            char16_t *copy = copyUtf16(inData->checkedSubject);
            inData->safeSubject = String(copy, length);
            HX_OBJ_WB_GET(inData, inData->safeSubject.raw_ref());
         }
         char16_t *own = const_cast<char16_t *>(inData->safeSubject.raw_wptr());
         if (cutStart)
         {
            // Both halves: a lookbehind sees the first
            start = own + inPos;
            before = start[-1];
            after = start[0];
            start[-1] = start[0] = 0xfffd;
         }
         if (cutEnd)
         {
            // The half after the end is not looked at
            end = own + inEnd;
            last = end[-1];
            end[-1] = 0xfffd;
         }
      }

      void restore()
      {
         if (end)
            end[-1] = last;
         if (start)
         {
            start[-1] = before;
            start[0] = after;
         }
      }
   };

   // After a failed match nothing reads the subject, but the cache kept it,
   // and its sanitized copy, for as long as the regex lived. Up to 1 MiB is
   // kept, so a failed matchSub between others on the same subject need not
   // check it again; a larger one is let go.
   void releaseLargeSubject()
   {
      size_t bytes = (size_t)checkedSubject.length * sizeof(char16_t);
      if (safeSubject.raw_ptr() != checkedSubject.raw_ptr())
         bytes *= 2;
      if (bytes > 1024 * 1024)
      {
         checkedSubject = String();
         safeSubject = String();
      }
   }
   #endif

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

         // Valid utf16 (see utf16Subject and CutPairs), so PCRE2_NO_UTF_CHECK
         // is safe
         utf16Subject(string);
         CutPairs cut(this, pos, pos+len);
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
      #endif
      // The 8-bit subject comes from utf8_str(), which validates, so
      // PCRE2_NO_UTF_CHECK is safe here
      PCRE2_SPTR8 subject = (PCRE2_SPTR8)string.utf8_str();
      pcre2_code_8 *code = rUtf8;
      pcre2_match_data_8 *data = match_data8;
      int n = regexp_match_span(len, subject, this, [=]() {
         int n = pcre2_match_8(code,subject,pos+len,pos,PCRE2_NO_UTF_CHECK,data,NULL);
         if (regexp_retry_without_jit(n))
            n = pcre2_match_8(code,subject,pos+len,pos,PCRE2_NO_UTF_CHECK|PCRE2_NO_JIT,data,NULL);
         return n;
      });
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
      #ifdef HX_SMART_STRINGS
      HX_MARK_MEMBER(checkedSubject);
      HX_MARK_MEMBER(safeSubject);
      #endif
   }
   #ifdef HXCPP_VISIT_ALLOCS
   void __Visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE
   {
      HX_VISIT_MEMBER(string);
      HX_VISIT_MEMBER(expr);
      #ifdef HX_SMART_STRINGS
      HX_VISIT_MEMBER(checkedSubject);
      HX_VISIT_MEMBER(safeSubject);
      #endif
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
      #ifdef HX_SMART_STRINGS
      d->releaseLargeSubject();
      #endif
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


