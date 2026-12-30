#include <hxcpp.h>
#include <hx/Scriptable.h>

#include "Cppia.h"


#include "sljit_src/sljitLir.c"

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
   #include <pthread.h>
   #define HX_JIT_WRITE_PROTECT
#endif


namespace hx
{

// On Apple Silicon, MAP_JIT memory is either writable or executable for the
// current thread, never both: generating or freeing code makes it writable for
// that long, and executable again before anything runs it. sljit's allocator
// switches it itself on macOS, but not on iOS and tvOS, and its alloc_chunk
// leaves the thread on writable.
struct JitWritable
{
   JitWritable() { set(true); }
   ~JitWritable() { set(false); }
   static void set(bool inWritable)
   {
      #ifdef HX_JIT_WRITE_PROTECT
      if (__builtin_available(macOS 11.0, iOS 14.0, tvOS 14.0, *))
         pthread_jit_write_protect_np(inWritable ? 0 : 1);
      #endif
   }
};

bool CppiaCompiler::canRun()
{
   static int sCanRun = -1;
   if (sCanRun<0)
   {
      #ifdef HX_JIT_CPU_UNSUPPORTED
      sCanRun = 0;
      #else
      JitWritable writable;
      #if (defined SLJIT_EXECUTABLE_ALLOCATOR && SLJIT_EXECUTABLE_ALLOCATOR)
      // A chunk mapped and released as sljit's allocator maps its own, MAP_JIT
      //  included. Allocating through the allocator left its free list as if a
      //  function had been made and freed, which moved where every later
      //  function went, and cost jitted loops and calls about 9% on Windows
      void *probe = alloc_chunk(CHUNK_SIZE);
      if (probe)
         free_chunk(probe, CHUNK_SIZE);
      #else
      void *probe = SLJIT_MALLOC_EXEC(16, NULL);
      if (probe)
         SLJIT_FREE_EXEC(probe, NULL);
      #endif
      sCanRun = probe ? 1 : 0;
      #endif
   }
   return sCanRun==1;
}

// On stderr where there is one, since stdout is the program's own output
#ifdef HX_ANDROID
#define JIT_NOTICE CPPIALOG
#else
#define JIT_NOTICE(...) fprintf(stderr, __VA_ARGS__)
#endif

void CppiaCompiler::reportCannotRun()
{
   static bool sReported = false;
   if (!sReported)
   {
      sReported = true;
      #ifdef HX_JIT_CPU_UNSUPPORTED
      JIT_NOTICE("cppia: the JIT is enabled but does not support " HX_JIT_CPU_UNSUPPORTED ", so scripts run in the interpreter\n");
      #else
      JIT_NOTICE("cppia: the JIT is enabled but cannot get executable memory here, so scripts run in the interpreter\n");
      #endif
   }
}

static void SLJIT_FUNC my_trace_func(const char *inText)
{
   printf("trace: %s\n", inText);
}
static void SLJIT_FUNC my_trace_strings(const char *inText, const char *inValue)
{
   printf("%s%s\n", inText, inValue);
}
static void SLJIT_FUNC my_trace_string(const char *inText, String *inValue)
{
   printf("%s%s\n", inText, JitLoad(inValue).out_str());
}

static void SLJIT_FUNC my_trace_ptr_func(const char *inText, hx::Object **inPtr)
{
   printf("%s = %p\n",inText, inPtr);
   //printf("*= %s\n", (*inPtr)->toString().out_str());
   //*(int *)0=0;
}
static void SLJIT_FUNC my_trace_int_func(const char *inText, int inValue)
{
   printf("%s = %d\n",inText, inValue);
}
static void SLJIT_FUNC my_trace_float_func(const char *inText, double *inValue)
{
   printf("%s = %f\n",inText, JitLoad(inValue));
}

static void SLJIT_FUNC my_trace_obj_func(const char *inText, hx::Object *inPtr)
{
   printf("%s = %s\n",inText, inPtr ? inPtr->__ToString().out_str() : "NULL" );
}

static hx::Object *SLJIT_FUNC intToObj(int inVal)
{
   return Dynamic(inVal).mPtr;
}
static void SLJIT_FUNC intToStr(int inVal, String *outString)
{
   JitStore(outString, String(inVal));
}
static void SLJIT_FUNC objToStr(hx::Object *inVal, String *outString)
{
   // An object's own toString may throw, and jitted code cannot be unwound:
   //  the exception becomes the pending one, which the caller checks for
   String text;
   TRY_NATIVE
   if (inVal)
      text = inVal->toString();
   CATCH_NATIVE
   JitStore(outString, text);
}
int SLJIT_FUNC objToInt(hx::Object *inVal)
{
   return inVal ? inVal->__ToInt() : 0;
}
// The Int Std.int gives for a Float the hardware's conversion may not, past an
//  Int or not a number. inVal may be a frame slot, which is only 4-byte aligned
static int SLJIT_FUNC floatToInt(double *inVal)
{
   return __int__(JitLoad(inVal));
}
static void SLJIT_FUNC objToFloat(hx::Object *inVal,double *outFloat)
{
   JitStore(outFloat, inVal ? inVal->__ToDouble() : 0.0);
}

static void *SLJIT_FUNC strToObj(String *inStr)
{
   return Dynamic(JitLoad(inStr)).mPtr;
}
// A String where a number is wanted, read as the interpreter reads it (ValToInt)
static int SLJIT_FUNC strToInt(String *inStr)
{
   return ValToInt(JitLoad(inStr));
}
static void SLJIT_FUNC strToFloat(String *inStr,double *outFloat)
{
   JitStore(outFloat, ValToFloat(JitLoad(inStr)));
}
static void *SLJIT_FUNC floatToObj(double *inDouble)
{
   return Dynamic(JitLoad(inDouble)).mPtr;
}

static void SLJIT_FUNC floatToStr(double *inDouble, String *outStr)
{
   JitStore(outStr, String(JitLoad(inDouble)));

}

static hx::Object * SLJIT_FUNC variantToObject(cpp::Variant *inVariant)
{
   return Dynamic( JitLoad(inVariant) ).mPtr;
}


static int SLJIT_FUNC variantToInt(cpp::Variant *inVariant)
{
   return JitLoad(inVariant);
}

static void SLJIT_FUNC variantToFloat(cpp::Variant *inVariant, double *outValue)
{
   JitStore(outValue, (double)JitLoad(inVariant));
}

static void SLJIT_FUNC variantToString(cpp::Variant *inVariant, String *outValue)
{
   String value;
   value = JitLoad(inVariant);
   JitStore(outValue, value);
}

static int SLJIT_FUNC strEqual(const String *inS0, const String *inS1)
{
   return JitLoad(inS0) == JitLoad(inS1);
}

static int SLJIT_FUNC strNotEqual(const String *inS0, const String *inS1)
{
   return JitLoad(inS0) != JitLoad(inS1);
}


int getJitTypeSize(JitType inType)
{
   switch(inType)
   {
      case jtAny : return sizeof(void *);
      case jtPointer : return sizeof(void *);
      case jtString : return sizeof(String);
      case jtFloat : return sizeof(double);
      case jtFloat32 : return sizeof(float);
      case jtInt : return sizeof(int);
      default:
        return 0;
   }
}


JitType getJitType(ExprType inType)
{
   switch(inType)
   {
      case etVoid:
         return jtAny;
      case etNull:
      case etObject:
         return jtPointer;
      case etString:
         return jtString;
      case etFloat:
         return jtFloat;
      case etInt:
         return jtInt;
   }
   return jtPointer;
}


bool isMemoryVal(const JitVal &inVal)
{
   switch(inVal.position)
   {
      case jposFrame:
      case jposLocal:
      case jposThis:
      case jposStar:
         return true;
      default:
         return false;
   }
}

int sLocalReg = SLJIT_SP;

JitReg sJitReturnReg(SLJIT_R0);

JitReg sJitArg0(SLJIT_R0);
JitReg sJitArg1(SLJIT_R1);
JitReg sJitArg2(SLJIT_R2);

JitReg sJitTemp0(SLJIT_R0);
JitReg sJitTemp1(SLJIT_R1);
JitReg sJitTemp2(SLJIT_R2);

JitReg sJitTempF0(SLJIT_FR0,jtFloat);
JitReg sJitTempF1(SLJIT_FR1,jtFloat);
JitReg sJitTempF2(SLJIT_FR2,jtFloat);
JitReg sJitTempF3(SLJIT_FR3,jtFloat);
JitReg sJitTempF4(SLJIT_FR4,jtFloat);
JitReg sJitTempF5(SLJIT_FR5,jtFloat);

int sCtxReg = SLJIT_S0;
int sFrameReg = SLJIT_S1;
int sThisReg = SLJIT_S2;

// Called from jitted prologues when a frame would pass stackEnd, to commit
// more of the script stack.  When it cannot grow, as jitted code cannot
// unwind C++ exceptions, follow the runtime convention: store the exception
// and let the emitted checkException route it.  Declared SLJIT_FUNC like
// every function jitted code calls: the C calling convention, cdecl on
// 32-bit x86
static void SLJIT_FUNC cppiaJitGrowStack(CppiaCtx *inCtx)
{
   if (!inCtx->growScriptStack(0))
      inCtx->exception = Dynamic(HX_CSTRING("Stack Overflow")).mPtr;
}

JitReg sJitCtx(SLJIT_S0,jtPointer);
JitReg sJitFrame(SLJIT_S1,jtPointer);
JitReg sJitThis(SLJIT_S2,jtPointer);


JitVal sJitCtxFrame = sJitCtx.star(jtPointer, offsetof(CppiaCtx,frame));
JitVal sJitCtxPointer = sJitCtx.star(jtPointer, offsetof(CppiaCtx,pointer));
JitVal sJitCtxStackEnd = sJitCtx.star(jtPointer, offsetof(CppiaCtx,stackEnd));

static double sZero = 0.0;

static void genRunEntryCopy(struct sljit_compiler *c, sljit_s32 inFrom, sljit_sw inFromOffset,
                            sljit_s32 inTo, sljit_sw inToOffset, int inSize);
static void genRunEntryTakeArgs(struct sljit_compiler *c, const JitRunEntryPlan &inPlan, sljit_s32 inFrame);
static void genRunEntryResult(struct sljit_compiler *c, const JitRunEntryPlan &inPlan, sljit_s32 inFrame,
                              sljit_s32 inResult, sljit_sw inResultOffset);



class CppiaJitCompiler : public CppiaCompiler
{
public:
   struct sljit_compiler *compiler;

   QuickVec<JumpId> allBreaks;
   QuickVec<JumpId> uncaught;
   LabelId continuePos;
   ThrowList *catching;
   OnReturnFunc onReturn;
   int onReturnStackSize;
   int lineOffset;

   bool usesCtx;
   bool usesThis;
   bool usesFrame;
   bool makesNativeCalls;

   // The plan of the run entry this code is, or null for the function's own code.
   //  A run entry keeps two words below the code's native temporaries: where the
   //  result goes, and the frame the context had, which it puts back
   const JitRunEntryPlan *entryPlan;
   enum { entryResultSlot = 0, entryFrameSlot = (int)sizeof(void *), entrySlotsSize = 2*(int)sizeof(void *) };
   // Each return, to the end, which writes the result, and the jump taken when
   //  the stack has no room for the frame
   QuickVec<JumpId> entryReturns;
   JumpId entryDeep;

   int localSize;
   int frameSize;
   int maxFrameSize;
   int baseFrameSize;

   int maxTempCount;
   int maxFTempCount;
   int maxLocalSize;

   // The locals that may live in registers, and how much the code uses each
   struct LocalSlot
   {
      int     stackPos;
      JitType type;
      int     weight;
      int     writes;
      int     reg;
   };
   std::vector<LocalSlot> localSlots;
   bool countingUses;
   int  loopDepth;
   // How many writes of any local the code so far makes
   int  allLocalWrites;
   // Saved registers past this, the frame and the context, and saved float
   //  registers, that hold locals
   int  localRegs;
   int  localFRegs;



   CppiaJitCompiler(int inFrameSize)
   {
      maxTempCount = 0;
      maxFTempCount = 0;
      maxLocalSize = 0;
      countingUses = true;
      loopDepth = 0;
      allLocalWrites = 0;
      localRegs = 0;
      localFRegs = 0;
      localSize = 0;
      compiler = 0;
      usesFrame = false;
      usesThis = false;
      usesCtx = false;
      makesNativeCalls = false;
      entryPlan = 0;
      entryDeep = 0;
      continuePos = 0;
      catching = 0;
      onReturn = 0;
      onReturnStackSize = 0;
      lineOffset = 0;
      maxFrameSize = frameSize = baseFrameSize = sizeof(void *) + inFrameSize;
   }


   ~CppiaJitCompiler()
   {
      if (compiler)
      {
         sljit_free_compiler(compiler);
         compiler = 0;
      }
   }

   int  getBaseSize() HXCPP_OVERRIDE
   {
      return baseFrameSize;
   }

   void setLineOffset( int inOffset ) HXCPP_OVERRIDE
   {
      lineOffset = inOffset;
   }
   int  getLineOffset( ) HXCPP_OVERRIDE
   {
      return lineOffset;
   }



   int getCurrentFrameSize() HXCPP_OVERRIDE
   {
      return frameSize;
   }
   void restoreFrameSize(int inSize) HXCPP_OVERRIDE
   {
      frameSize = inSize;
   }

   void addFrame(ExprType inType) HXCPP_OVERRIDE
   {
      frameSize += getJitTypeSize( getJitType(inType) );
      if (frameSize>maxFrameSize)
         maxFrameSize = frameSize;
   }


   // The scratch registers the code uses, which include those the arguments of
   //  its native calls go in. sljit keeps the shadow space a call wants on
   //  64-bit Windows in every frame itself
   int scratchCount()
   {
      // A run entry is given the closure and the arguments in R1 and R2
      return std::max(maxTempCount, entryPlan ? 3 : 1);
   }

   // Saved registers for locals, past the context, frame and this, the scratch
   //  registers leave. On 32-bit x86 those past the first three are kept in
   //  memory by sljit, so frame slots are as good
   int freeLocalRegs()
   {
      #if (defined SLJIT_CONFIG_X86_32 && SLJIT_CONFIG_X86_32)
      return 0;
      #else
      int saveds = std::min( (int)SLJIT_NUMBER_OF_SAVED_REGISTERS, (int)SLJIT_NUMBER_OF_REGISTERS - scratchCount() );
      return std::max(saveds - 3, 0);
      #endif
   }

   // Saved float registers for locals, none where the calling convention
   //  saves no float register, as on x86-64 outside Windows
   int freeLocalFRegs()
   {
      #if (defined SLJIT_CONFIG_X86_32 && SLJIT_CONFIG_X86_32)
      return 0;
      #else
      int fsaveds = std::min( (int)SLJIT_NUMBER_OF_SAVED_FLOAT_REGISTERS, (int)SLJIT_NUMBER_OF_FLOAT_REGISTERS - maxFTempCount );
      return std::max(fsaveds, 0);
      #endif
   }

   void beginGeneration() HXCPP_OVERRIDE
   {
      // The second measure can need more scratch registers than the first,
      //  and so leave too few saved registers for the locals: they stay in the
      //  frame then, as the first pass measured them
      if (localRegs>freeLocalRegs() || localFRegs>freeLocalFRegs())
         clearLocalRegisters();
      countingUses = false;

      compiler = sljit_create_compiler(NULL);

      int options = 0;
      // S0 is the context, the function's one argument, S1 the frame and S2
      //  this, then the locals in registers. This is read from the frame
      if (usesThis)
         usesFrame = true;
      int saveds = 3 + localRegs;
      int scratches = scratchCount();

      if (entryPlan)
      {
         sljit_emit_enter(compiler, options, SLJIT_ARGS4(32, P, P_R, P_R, P), scratches | SLJIT_ENTER_FLOAT(maxFTempCount),
                          saveds | SLJIT_ENTER_FLOAT(localFRegs), maxLocalSize);
         usesCtx = true;
         beginRunEntry();
      }
      else
      {
         sljit_emit_enter(compiler, options, SLJIT_ARGS1V(P), scratches | SLJIT_ENTER_FLOAT(maxFTempCount),
                          saveds | SLJIT_ENTER_FLOAT(localFRegs), maxLocalSize);
         usesCtx = true;

         if (usesFrame)
         {
            move( sJitFrame, sJitCtxFrame );
            if (makesNativeCalls)
                add( sJitCtxPointer, sJitFrame, maxFrameSize );
         }
      }

      if (usesThis)
         move( sJitThis, JitFramePos(0) );

      frameSize = baseFrameSize;
      localSize = entryPlan ? entrySlotsSize : 0;
      uncaught.setSize(0);
      catching = 0;

      // A run entry has checked the whole frame fits
      if (usesFrame && makesNativeCalls && !entryPlan)
      {
         // Deep jit-to-jit recursion bypasses the interpreter's stack check.
         // Emitted after the throw lists reset so the exception jump binds.
         JumpId stackOk = compare( cmpP_LESS, sJitCtxPointer, sJitCtxStackEnd, 0 );
         callNative( (void *)cppiaJitGrowStack, sJitCtx.as(jtPointer) );
         checkException();
         comeFrom(stackOk);
      }
   }

   // A run entry's start, in place of the function's: the context in S0 and
   //  where the result goes in S1, the closure in R1 and the arguments in R2. It
   //  keeps where the result goes and the context's frame, and makes the frame
   //  at the context's pointer, in S1, as enterFrame and the run entry did
   void beginRunEntry()
   {
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_MEM1(SLJIT_SP), entryResultSlot, SLJIT_S1, 0);
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_S1, 0, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,pointer));

      // A frame the stack has no room for, which the function's own code would
      //  grow the stack for, is the typed call's to make
      sljit_emit_op2(compiler, SLJIT_ADD, SLJIT_R0, 0, SLJIT_S1, 0, SLJIT_IMM, maxFrameSize);
      entryDeep = sljit_emit_cmp(compiler, SLJIT_GREATER_EQUAL, SLJIT_R0, 0, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,stackEnd));

      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_R0, 0, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,frame));
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_MEM1(SLJIT_SP), entryFrameSlot, SLJIT_R0, 0);
      genRunEntryTakeArgs(compiler, *entryPlan, SLJIT_S1);
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,frame), SLJIT_S1, 0);
      sljit_emit_op2(compiler, SLJIT_ADD, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,pointer), SLJIT_S1, 0, SLJIT_IMM, maxFrameSize);
   }

   // A run entry's end, which each return comes to: the result, unless the code
   //  threw, which leaves the exception in the context for the typed call to
   //  throw, then the context's frame and pointer as they were
   void finishRunEntry()
   {
      for(int i=0;i<entryReturns.size();i++)
         comeFrom(entryReturns[i]);
      entryReturns.setSize(0);

      struct sljit_jump *threw = sljit_emit_cmp(compiler, SLJIT_NOT_EQUAL, SLJIT_MEM1(SLJIT_S0), offsetof(hx::StackContext,exception), SLJIT_IMM, 0);
      genRunEntryResult(compiler, *entryPlan, SLJIT_S1, SLJIT_MEM1(SLJIT_SP), entryResultSlot);
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,pointer), SLJIT_S1, 0);
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_R0, 0, SLJIT_MEM1(SLJIT_SP), entryFrameSlot);
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,frame), SLJIT_R0, 0);
      sljit_emit_return(compiler, SLJIT_MOV32, SLJIT_IMM, 0);

      sljit_set_label(threw, sljit_emit_label(compiler));
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,pointer), SLJIT_S1, 0);
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_R0, 0, SLJIT_MEM1(SLJIT_SP), entryFrameSlot);
      sljit_emit_op1(compiler, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,frame), SLJIT_R0, 0);
      sljit_emit_return(compiler, SLJIT_MOV32, SLJIT_IMM, 2);

      sljit_set_label(entryDeep, sljit_emit_label(compiler));
      sljit_emit_return(compiler, SLJIT_MOV32, SLJIT_IMM, 1);
   }

   void setRunEntry(const JitRunEntryPlan *inPlan) HXCPP_OVERRIDE
   {
      entryPlan = inPlan;
      // It puts the arguments in the frame and reads the result from it
      usesFrame = true;
      localSize = maxLocalSize = entrySlotsSize;
   }

   CppiaFunc finishGeneration() HXCPP_OVERRIDE
   {
      for(int i=0;i<uncaught.size();i++)
         comeFrom(uncaught[i]);
      uncaught.setSize(0);

      if (onReturn)
         onReturn(this, onReturnStackSize);

      if (entryPlan)
         finishRunEntry();
      else
         sljit_emit_return_void(compiler);
      CppiaFunc func;
      {
         JitWritable writable;
         func = (CppiaFunc)sljit_generate_code(compiler, 0, NULL);
      }
      sljit_free_compiler(compiler);
      compiler = 0;
      return func;
   }


   int  allocTempSize(int size) HXCPP_OVERRIDE
   {
      int result = localSize;
      localSize += size;
      if (localSize>maxLocalSize)
         maxLocalSize = localSize;
      return result;
   }

   void freeTempSize(int inSize) HXCPP_OVERRIDE
   {
      localSize -= inSize;
   }


   int  allocTemp(JitType inType) HXCPP_OVERRIDE
   {
      return allocTempSize(getJitTypeSize(inType));
   }

   void freeTemp(JitType inType) HXCPP_OVERRIDE
   {
      freeTempSize( getJitTypeSize(inType) );
   }

   LabelId setContinuePos(LabelId inNewPos) HXCPP_OVERRIDE
   {
      LabelId oldPos = continuePos;
      continuePos = inNewPos;
      return oldPos;
   }

   // Outside a loop there is nowhere to go, and sljit asserted, ending the
   //  process. Haxe emits neither there, so only a malformed file has one. The
   //  first pass, which only measures, has no labels, so it cannot tell
   void  addContinue() HXCPP_OVERRIDE
   {
      if (compiler && !continuePos)
         setError("Continue outside a loop");
      jump(continuePos);
   }

   void addBreak() HXCPP_OVERRIDE
   {
      if (compiler && !continuePos)
         setError("Break outside a loop");
      allBreaks.push( jump(0) );
   }

   void swapBreakList(QuickVec<JumpId> &ioBreakList) HXCPP_OVERRIDE
   {
      allBreaks.swap(ioBreakList);
   }

   void setBreakTarget() HXCPP_OVERRIDE
   {
      for(int i=0;i<allBreaks.size();i++)
         comeFrom(allBreaks[i]);
      allBreaks.setSize(0);
   }


   void setFunctionDebug() HXCPP_OVERRIDE
   {
   }

   void setLineDebug() HXCPP_OVERRIDE
   {
   }

   void setOnReturn( OnReturnFunc inFunc, int inStackSize ) HXCPP_OVERRIDE
   {
      onReturn = inFunc;
      onReturnStackSize = inStackSize;
   }

   // Scriptable?
   void addReturn() HXCPP_OVERRIDE
   {
      if (onReturn)
         onReturn(this, onReturnStackSize);

      if (compiler)
      {
         if (entryPlan)
            entryReturns.push( jump() );
         else
            sljit_emit_return_void(compiler);
      }
   }


   // Calls a function that takes word or pointer arguments in R0, R1 and R2,
   // and leaves a word or pointer result, if it has one, in R0
   void emit_icall(sljit_s32 inArgTypes, sljit_s32 inType, sljit_sw inWhere)
   {
      if (compiler)
         sljit_emit_icall(compiler, SLJIT_CALL, inArgTypes, inType, inWhere);
   }

   void emit_call_native(void *func, sljit_s32 inArgTypes)
   {
      emit_icall(inArgTypes, SLJIT_IMM, SLJIT_FUNC_ADDR(func));
   }

   JumpId jump(LabelId inTo=0) HXCPP_OVERRIDE
   {
      if (compiler)
      {
         JumpId result = sljit_emit_jump(compiler, SLJIT_JUMP);
         if (inTo)
            sljit_set_label(result, inTo);

         return result;
      }
      return 0;
   }

   void jump(const JitVal &inWhere) HXCPP_OVERRIDE
   {
      sljit_sw t = getTarget(inWhere);
      if (compiler)
         sljit_emit_ijump(compiler, SLJIT_JUMP, t, getData(inWhere) );
   }

   JumpId compare(JitCompare condition, const JitVal &v0, const JitVal &v1, LabelId andJump) HXCPP_OVERRIDE
   {
      sljit_sw t0 = getTarget(v0);
      sljit_sw t1 = getTarget(v1);
      if (compiler)
      {
         JumpId result = sljit_emit_cmp(compiler, condition, t0, getData(v0), t1, getData(v1) );
         if (andJump)
            sljit_set_label(result, andJump);
         return result;
      }
      return 0;
   }


   JumpId fcompare(JitCompare condition, const JitVal &v0, const JitVal &v1, LabelId andJump,bool inReverse) HXCPP_OVERRIDE
   {
      sljit_sw t0 = getTarget(v0);
      sljit_sw t1 = getTarget(v1);
      if (compiler)
      {
         // With a NaN, only != holds, so only != jumps; reversed, the test is
         // the negation, which jumps on NaN unless it is ==
         bool jumpOnNan = condition==cmpD_NOT_EQUAL;
         if (inReverse)
         {
            jumpOnNan = !jumpOnNan;
            condition = (JitCompare)( (int)condition ^ 0x01 );
         }

         // sljit's ordered and unordered types say what a NaN does, which its
         // plain ones leave unspecified
         sljit_s32 type = 0;
         switch( (int)condition & ~SLJIT_32 )
         {
            case cmpD_EQUAL:
               type = jumpOnNan ? SLJIT_UNORDERED_OR_EQUAL : SLJIT_ORDERED_EQUAL; break;
            case cmpD_NOT_EQUAL:
               type = jumpOnNan ? SLJIT_UNORDERED_OR_NOT_EQUAL : SLJIT_ORDERED_NOT_EQUAL; break;
            case cmpD_LESS:
               type = jumpOnNan ? SLJIT_UNORDERED_OR_LESS : SLJIT_ORDERED_LESS; break;
            case cmpD_GREATER_EQUAL:
               type = jumpOnNan ? SLJIT_UNORDERED_OR_GREATER_EQUAL : SLJIT_ORDERED_GREATER_EQUAL; break;
            case cmpD_GREATER:
               type = jumpOnNan ? SLJIT_UNORDERED_OR_GREATER : SLJIT_ORDERED_GREATER; break;
            case cmpD_LESS_EQUAL:
               type = jumpOnNan ? SLJIT_UNORDERED_OR_LESS_EQUAL : SLJIT_ORDERED_LESS_EQUAL; break;
            default:
               setError("Unknown float compare");
         }

         JumpId result = sljit_emit_fcmp(compiler, type | ((int)condition & SLJIT_32), t0, getData(v0), t1, getData(v1) );
         if (andJump)
            sljit_set_label(result, andJump);
         return result;
      }
      return 0;
   }


   JumpId scompare(JitCompare condition, const JitVal &v0, const JitVal &v1, LabelId andJump) HXCPP_OVERRIDE
   {
      switch(condition)
      {
         case cmpP_EQUAL:
            callNative( (void *)strEqual, v0, v1 );
            break;
         case cmpP_NOT_EQUAL:
            callNative( (void *)strNotEqual, v0, v1 );
            break;
         default:
            setError("Unknown string compare");
      }
      return compare(cmpI_NOT_EQUAL, sJitReturnReg.as(jtInt), (int)0, andJump);
   }

   // Link
   void  comeFrom(JumpId inJump) HXCPP_OVERRIDE
   {
      if (compiler)
      {
         sljit_label *label =  sljit_emit_label(compiler);
         sljit_set_label(inJump, label);
      }
   }
   LabelId addLabel() HXCPP_OVERRIDE
   {
      if (compiler)
         return sljit_emit_label(compiler);
      return  0;
   }


   JitVal  addLocal(const char *inName, JitType inType) HXCPP_OVERRIDE
   {
      return JitVal();
   }

   JitVal  functionArg(int inIndex) HXCPP_OVERRIDE
   {
      return JitVal();
   }


   static bool slotBefore(const LocalSlot &inSlot, int inStackPos)
   {
      return inSlot.stackPos<inStackPos;
   }

   // The slots are kept in the order of their frame positions
   LocalSlot *findLocal(int inStackPos)
   {
      std::vector<LocalSlot>::iterator i = std::lower_bound(localSlots.begin(), localSlots.end(), inStackPos, slotBefore);
      if (i!=localSlots.end() && i->stackPos==inStackPos)
         return &*i;
      return 0;
   }

   void declareLocal(int inStackPos, JitType inType) HXCPP_OVERRIDE
   {
      std::vector<LocalSlot>::iterator i = std::lower_bound(localSlots.begin(), localSlots.end(), inStackPos, slotBefore);
      if (i!=localSlots.end() && i->stackPos==inStackPos)
         return;
      LocalSlot slot = { inStackPos, inType, 0, 0, 0 };
      localSlots.insert(i, slot);
   }

   JitVal local(int inStackPos, JitType inType, bool inWrite) HXCPP_OVERRIDE
   {
      if (inWrite)
         allLocalWrites++;
      LocalSlot *slot = findLocal(inStackPos);
      if (slot)
      {
         if (countingUses)
         {
            // A use in a loop counts as eight outside it, and so on, to three deep
            int weight = 1;
            for(int d=0; d<loopDepth && d<3; d++)
               weight *= 8;
            slot->weight += weight;
         }
         if (inWrite)
            slot->writes++;
         if (slot->reg)
         {
            if (inType!=slot->type)
               setError("Local register used as another type");
            return JitReg(slot->reg, inType);
         }
      }
      return JitFramePos(inStackPos, inType);
   }

   int localWrites(int inStackPos) HXCPP_OVERRIDE
   {
      LocalSlot *slot = findLocal(inStackPos);
      return slot ? slot->writes : 0;
   }

   int localWrites() HXCPP_OVERRIDE
   {
      return allLocalWrites;
   }

   bool countingLocals() HXCPP_OVERRIDE
   {
      return countingUses;
   }

   void beginLoop() HXCPP_OVERRIDE { loopDepth++; }
   void endLoop() HXCPP_OVERRIDE { loopDepth--; }

   void clearLocalRegisters()
   {
      for(size_t i=0;i<localSlots.size();i++)
         localSlots[i].reg = 0;
      localRegs = 0;
      localFRegs = 0;
   }

   static bool heavierSlot(const LocalSlot &a, const LocalSlot &b)
   {
      if (a.weight!=b.weight)
         return a.weight>b.weight;
      return a.stackPos<b.stackPos;
   }

   bool chooseLocalRegisters() HXCPP_OVERRIDE
   {
      countingUses = false;
      clearLocalRegisters();

      // A register costs a save and a restore on each call, so a local is
      //  given one only for a few uses, or any in a loop
      const int minWeight = 3;
      int intFree = freeLocalRegs();
      int floatFree = freeLocalFRegs();

      std::vector<LocalSlot> byWeight(localSlots);
      std::sort(byWeight.begin(), byWeight.end(), heavierSlot);
      for(size_t i=0;i<byWeight.size();i++)
      {
         if (byWeight[i].weight<minWeight)
            break;
         LocalSlot *slot = findLocal(byWeight[i].stackPos);
         if (slot->type==jtFloat)
         {
            if (localFRegs<floatFree)
               slot->reg = SLJIT_FS(localFRegs++);
         }
         else if (localRegs<intFree)
            slot->reg = SLJIT_S(3 + localRegs++);
      }

      if (!localRegs && !localFRegs)
         return false;

      // The next pass measures again from the start
      frameSize = baseFrameSize;
      localSize = 0;
      loopDepth = 0;
      continuePos = 0;
      catching = 0;
      uncaught.setSize(0);
      allBreaks.setSize(0);
      for(size_t i=0;i<localSlots.size();i++)
         localSlots[i].writes = 0;
      return true;
   }



   void emit_op1(sljit_s32 op, const JitVal &inArg0, const JitVal &inArg1)
   {
      sljit_sw t0 = getTarget(inArg0);
      sljit_sw t1 = getTarget(inArg1);
      if (compiler)
         sljit_emit_op1(compiler, op, t0, getData(inArg0), t1, getData(inArg1) );
   }


   void emit_op2(sljit_s32 op, const JitVal &inArg0, const JitVal &inArg1, const JitVal inArg2)
   {
      sljit_sw t0 = getTarget(inArg0);
      sljit_sw t1 = getTarget(inArg1);
      sljit_sw t2 = getTarget(inArg2);
      if (compiler)
         sljit_emit_op2(compiler, op, t0, getData(inArg0), t1, getData(inArg1), t2, getData(inArg2) );
   }

   void emit_fop1(sljit_s32 op, const JitVal &inArg0, const JitVal &inArg1)
   {
      sljit_sw t0 = getTarget(inArg0);
      sljit_sw t1 = getTarget(inArg1);
      if (compiler)
         sljit_emit_fop1(compiler, op, t0, getData(inArg0), t1, getData(inArg1) );
   }

   void emit_fop2(sljit_s32 op, const JitVal &inArg0, const JitVal &inArg1, const JitVal inArg2)
   {
      sljit_sw t0 = getTarget(inArg0);
      sljit_sw t1 = getTarget(inArg1);
      sljit_sw t2 = getTarget(inArg2);
      if (compiler)
         sljit_emit_fop2(compiler, op, t0, getData(inArg0), t1, getData(inArg1), t2, getData(inArg2) );
   }


   void setError(const char *inError) HXCPP_OVERRIDE
   {
      throw inError;
   }

   void crash() HXCPP_OVERRIDE
   {
      if (compiler)
         sljit_emit_op0(compiler, SLJIT_BREAKPOINT);
      //move(sJitTemp0, (void *)0);
      //move(sJitTemp0.star(), (void *)0);
   }


   // The prologue only loads the frame and this registers when something uses them
   void noteSavedReg(int inReg)
   {
      if (inReg==sFrameReg)
         usesFrame = true;
      else if (inReg==sThisReg)
         usesThis = true;
   }

   sljit_s32 getTarget(const JitVal &inVal)
   {
      switch(inVal.position)
      {
         case jposRegister:
            if (inVal.type==jtFloat || inVal.type==jtFloat32)
            {
               // A local's saved float register is not a scratch one
               if (inVal.reg0>=maxFTempCount && inVal.reg0<=SLJIT_NUMBER_OF_FLOAT_REGISTERS - localFRegs)
                  maxFTempCount = inVal.reg0+1;
            }
            else if (inVal.reg0<=3 && inVal.reg0>=maxTempCount)
               maxTempCount = inVal.reg0;
            if (inVal.reg0==sFrameReg)
               usesFrame = true;
            else if (inVal.reg0==sThisReg)
               usesThis = true;

            return inVal.reg0;

         case jposLocal:
            return SLJIT_MEM1(SLJIT_SP);

         case jposStar:
            if (inVal.reg0<=3 && inVal.reg0>=maxTempCount)
               maxTempCount = inVal.reg0;
            noteSavedReg(inVal.reg0);
            return SLJIT_MEM1(inVal.reg0);

         case jposStarReg:
            if (inVal.reg0<=3 && inVal.reg0>=maxTempCount)
               maxTempCount = inVal.reg0;
            if (inVal.reg1<=3 && inVal.reg1>=maxTempCount)
               maxTempCount = inVal.reg1;
            noteSavedReg(inVal.reg0);
            noteSavedReg(inVal.reg1);
            return SLJIT_MEM2(inVal.reg0,inVal.reg1);


         case jposFrame:
            usesFrame = true;
            return SLJIT_MEM1(SLJIT_S1);

         case jposThis:
            usesThis = true;
            return SLJIT_MEM1(SLJIT_S2);

         case jposPointerVal:
         case jposIntVal:
         //case jposFloatVal:
            return SLJIT_IMM;

         case jposAbsolute:
            return SLJIT_MEM0();


         case jposDontCare:
            setError("No position specification");
            break;

         default:
            setError("Invalid position specification");
      }

      // ???
      return SLJIT_IMM;
   }

   sljit_sw getData(const JitVal &inVal)
   {
      switch(inVal.position)
      {
         case jposPointerVal:
         case jposAbsolute:
            return (sljit_sw)inVal.pVal;

         case jposIntVal:
            return (sljit_sw)inVal.iVal;

         //case jposFloatVal:
            // ? dval pointer?
            //return (sljit_sw)inVal.dVal;

         case jposStarReg:
            return (sljit_sw)inVal.offset;

         default:
            return (sljit_sw)inVal.offset;
      }
   }

   JitType getCommonType(const JitVal &inV1, const JitVal &inV2)
   {
      if (inV1.type==jtAny)
         return inV2.type;
      if (inV2.type==jtAny)
         return inV1.type;
      if (inV1.type==jtByte || inV2.type==jtByte)
         return jtByte;
      if (inV1.type==jtShort || inV2.type==jtShort)
         return jtShort;

      // Copying parts into string ...
      if (inV1.type==jtString && inV2.type==jtInt)
         return jtInt;
      if (inV1.type==jtString && inV2.type==jtPointer)
         return jtPointer;
      if (inV1.type==jtInt && inV2.type==jtString)
         return jtInt;
      if (inV1.type==jtPointer && inV2.type==jtString)
         return jtPointer;

      if (inV1.type==jtInt && (inV2.type==jtByte || inV2.type==jtShort))
         return inV1.type;

      // Pointer + Int
      if ( (inV1.type==jtInt||inV2.type==jtInt) && (inV1.type==jtPointer||inV2.type==jtPointer))
         return jtPointer;

      // TODO
      if (inV1.type!=inV2.type)
         setError("Type mismatch");

      return inV1.type;
   }


   // May required indirect offsets
   void move(const JitVal &inDest, const JitVal &inSrc) HXCPP_OVERRIDE
   {
      if (inDest==inSrc || !inDest.valid())
         return;

      if (inDest.type==jtFloat32 && inSrc.type==jtFloat)
      {
         emit_fop1(SLJIT_CONV_F32_FROM_F64, inDest, inSrc);
         return;
      }
      if (inDest.type==jtFloat && inSrc.type==jtFloat32)
      {
         emit_fop1(SLJIT_CONV_F64_FROM_F32, inDest, inSrc);
         return;
      }

      switch(getCommonType(inDest,inSrc))
      {
         case jtInt:
            emit_op1(SLJIT_MOV_S32, inDest, inSrc);
            break;
         case jtPointer:
            if (inSrc.reg0==sLocalReg && inSrc.position==jposRegister)
            {
               sljit_s32 tDest = getTarget(inDest);
               if (compiler)
                  sljit_get_local_base(compiler, tDest, getData(inDest), inSrc.offset );
            }
            else
               emit_op1(SLJIT_MOV_P, inDest, inSrc);
            break;
         case jtFloat:
            emit_fop1(SLJIT_MOV_F64, inDest, inSrc);
            break;

         case jtFloat32:
            emit_fop1(SLJIT_MOV_F32, inDest, inSrc);
            break;

         case jtByte:
            emit_op1(SLJIT_MOV32_U8, inDest, inSrc);
            break;

         case jtShort:
            emit_op1(SLJIT_MOV32_U16, inDest, inSrc);
            break;

         case jtString:
            if (!isMemoryVal(inDest) || !isMemoryVal(inSrc))
            {
               setError("Bad string move");
            }
            else
            {
               emit_op1(SLJIT_MOV_S32, inDest.as(jtInt), inSrc.as(jtInt));
               emit_op1(SLJIT_MOV_P, inDest.as(jtPointer) + StringOffset::Ptr, inSrc.as(jtPointer) + StringOffset::Ptr);
            }
            break;

         case jtVoid:
         case jtUnknown:
         case jtAny:
            setError("Bad move target");
      }
   }


   void setMaxPointer() HXCPP_OVERRIDE
   {
      add( sJitCtxPointer, sJitFrame, maxFrameSize );
      JumpId stackOk = compare( cmpP_LESS, sJitCtxPointer, sJitCtxStackEnd, 0 );
      callNative( (void *)cppiaJitGrowStack, sJitCtx.as(jtPointer) );
      checkException();
      comeFrom(stackOk);
   }

   void makeAddress(const JitVal &outAddress, const JitVal &inSrc)
   {
      if (inSrc.offset==0)
      {
         move(outAddress, inSrc.getReg() );
      }
      else
      {
         add(outAddress, inSrc.getReg(), inSrc.offset );
      }
   }

   // Whether inVal is memory found through a scratch register, which code that
   //  works in the scratch registers would overwrite before storing to it
   static bool throughScratch(const JitVal &inVal)
   {
      if (inVal.position!=jposStar && inVal.position!=jposStarReg)
         return false;
      if (inVal.reg0==SLJIT_R0 || inVal.reg0==SLJIT_R1 || inVal.reg0==SLJIT_R2)
         return true;
      return inVal.position==jposStarReg &&
             (inVal.reg1==SLJIT_R0 || inVal.reg1==SLJIT_R1 || inVal.reg1==SLJIT_R2);
   }

   // Whether writing inTarget, a register, moves inSrc, memory found through it
   static bool writeMoves(const JitVal &inTarget, const JitVal &inSrc)
   {
      if (inTarget.position!=jposRegister || (inSrc.position!=jposStar && inSrc.position!=jposStarReg))
         return false;
      return inSrc.reg0==inTarget.reg0 || (inSrc.position==jposStarReg && inSrc.reg1==inTarget.reg0);
   }

   // The hardware's conversion of a Float to an Int is Std.int's in the Int
   //  range. For a Float past it, or NaN, x86 gives -2147483648, and others
   //  saturate to -2147483648 or 2147483647, giving 0 for NaN as Std.int does.
   //  Jumps to one of ioMaybe when inResult, the conversion, is one of those,
   //  which a Float in the range can give as well
   void jumpIfMaybeUnconverted(const JitVal &inResult, std::vector<JumpId> &ioMaybe)
   {
      ioMaybe.push_back( compare(cmpI_EQUAL, inResult.as(jtInt), (int)0x80000000, 0) );
      #if !(defined(SLJIT_CONFIG_X86) && SLJIT_CONFIG_X86)
      ioMaybe.push_back( compare(cmpI_EQUAL, inResult.as(jtInt), (int)0x7fffffff, 0) );
      #endif
   }

   // Loads the object at inSrc into sJitTemp0 and falls through when it is an Int
   //  box. outNull jumps when it is null, and outNotInt when it is any other
   //  object, its vtable then in sJitTemp1
   void genIntBoxCheck(const JitVal &inSrc, JumpId &outNull, JumpId &outNotInt)
   {
      move(sJitTemp0.as(jtPointer), inSrc.as(jtPointer));
      outNull = compare(cmpP_ZERO, sJitTemp0.as(jtPointer), (void *)0, 0);
      move(sJitTemp1.as(jtPointer), sJitTemp0.star(jtPointer));
      outNotInt = compare(cmpP_NOT_EQUAL, sJitTemp1.as(jtPointer), JitVal(gIntBoxVTable), 0);
   }


   void convert(const JitVal &inSrc, ExprType inSrcType, const JitVal &inTarget, ExprType inToType, bool asBool=false) HXCPP_OVERRIDE
   {
      if (!inTarget.valid())
         return;

      if (inSrcType==inToType)
      {
         JitType jt = getJitType(inSrcType);
         getTarget(inSrc.as(jt));
         getTarget(inTarget.as(jt));
         move( inTarget.as(jt), inSrc.as(jt) );
      }
      else if (inToType==etObject)
      {
         switch(inSrcType)
         {
            case etInt:
               if (asBool)
               {
                  JumpId isFalse = compare( cmpI_ZERO, inSrc.as(jtInt), 0, 0);
                  move(inTarget.as(jtPointer), (void *)Dynamic(true).mPtr);
                  JumpId done = jump();
                  comeFrom(isFalse);
                  move(inTarget.as(jtPointer), (void *)Dynamic(false).mPtr);
                  comeFrom(done);
               }
               else
               {
                  callNative( (void *)intToObj, inSrc.as(jtInt));
                  if (inTarget!=sJitReturnReg)
                     emit_op1(SLJIT_MOV_P, inTarget, sJitReturnReg.as(jtPointer));
               }
               break;

            case etFloat:
               callNative( (void *)floatToObj, inSrc.as(jtFloat));
               if (inTarget!=sJitReturnReg)
                  emit_op1(SLJIT_MOV_P, inTarget, sJitReturnReg);
               break;

            case etObject:
               move(inTarget.as(jtPointer), inSrc.as(jtPointer));
               break;

            case etString:
               add( sJitArg0, inSrc.getReg().as(jtPointer), inSrc.offset );
               callNative( (void *)strToObj, sJitArg0);
               if (inTarget!=sJitReturnReg)
                  emit_op1(SLJIT_MOV_P, inTarget, sJitReturnReg.as(jtPointer));
               break;

            default:
               move(inTarget, (void *)0);
         }
      }
      else if (inToType==etString)
      {
         switch(inSrcType)
         {
            case etInt:
               if (asBool)
               {
                  JumpId isFalse = compare( cmpI_ZERO, inSrc.as(jtInt), 0, 0);
                  move(inTarget.as(jtInt), 4);
                  move(inTarget.as(jtPointer)+StringOffset::Ptr, (void *)String(true).out_str() );
                  JumpId done = jump();
                  comeFrom(isFalse);
                  move(inTarget.as(jtInt), 5);
                  move(inTarget.as(jtPointer)+StringOffset::Ptr, (void *)String(false).out_str() );
                  comeFrom(done);
               }
               else
               {
                  if (inSrc.uses(SLJIT_R1))
                  {
                     move(sJitArg0.as(jtInt), inSrc.as(jtInt));
                     add( sJitTemp1, inTarget.getReg(), inTarget.offset );
                     callNative( (void *)intToStr, sJitArg0.as(jtInt), sJitTemp1.as(jtPointer));
                  }
                  else
                  {
                     makeAddress(sJitTemp1,inTarget);
                     callNative( (void *)intToStr, inSrc.as(jtInt), sJitTemp1.as(jtPointer) );
                  }
               }
               break;
            case etFloat:
               makeAddress(sJitTemp1,inTarget);
               callNative( (void *)floatToStr, inSrc.as(jtFloat), sJitTemp1 );
               break;

            case etObject:
               if (inSrc.uses(SLJIT_R1))
               {
                  move(sJitArg0.as(jtPointer), inSrc.as(jtPointer));
                  add( sJitTemp1, inTarget.getReg(), inTarget.offset );
                  callNative( (void *)objToStr, sJitArg0.as(jtPointer), sJitTemp1.as(jtPointer) );
               }
               else
               {
                  makeAddress(sJitTemp1,inTarget);
                  callNative( (void *)objToStr, inSrc.as(jtPointer), sJitTemp1.as(jtPointer) );
               }
               checkException();
               break;


            default:
               printf("TODO - other to string\n");
         }
      }
      else if (inToType==etFloat)
      {
         switch(inSrcType)
         {
            case etInt:
               // The destination of int->float is the FLOAT operand - the swapped
               // tags made register accounting attribute it to the wrong class
               emit_fop1( SLJIT_CONV_F64_FROM_S32, inTarget.as(jtFloat), inSrc.as(jtInt) );
               break;

            case etObject:
               {
                  JitVal src = inSrc.as(jtPointer);
                  JumpId done[2] = { 0, 0 };
                  JumpId isNull = 0;
                  JumpId notFloat = 0;
                  bool inLine = !throughScratch(inTarget);
                  // An Int or a Float box gives its value in line, as __ToDouble
                  //  does. Null and other objects take objToFloat
                  if (inLine)
                  {
                     JumpId notInt = 0;
                     genIntBoxCheck(inSrc, isNull, notInt);
                     emit_fop1(SLJIT_CONV_F64_FROM_S32, inTarget.as(jtFloat), sJitTemp0.star(jtInt, gIntBoxValueOffset));
                     done[0] = jump();
                     comeFrom(notInt);
                     notFloat = compare(cmpP_NOT_EQUAL, sJitTemp1.as(jtPointer), JitVal(gFloatBoxVTable), 0);
                     move(inTarget.as(jtFloat), sJitTemp0.star(jtFloat, gFloatBoxValueOffset));
                     done[1] = jump();
                     comeFrom(isNull);
                     comeFrom(notFloat);
                     src = sJitTemp0.as(jtPointer);
                  }
                  else if (inSrc.uses(SLJIT_R1))
                  {
                     move(sJitArg0.as(jtPointer), src);
                     src = sJitArg0.as(jtPointer);
                  }

                  if (isMemoryVal(inTarget))
                  {
                     makeAddress(sJitTemp1,inTarget);
                     callNative( (void *)objToFloat, src, sJitTemp1.as(jtPointer) );
                  }
                  else
                  {
                     JitTemp temp(this,jtFloat);
                     makeAddress(sJitTemp1,temp);
                     callNative( (void *)objToFloat, src, sJitTemp1.as(jtPointer) );
                     move(inTarget,temp);
                  }

                  if (inLine)
                  {
                     comeFrom(done[0]);
                     comeFrom(done[1]);
                  }
               }
               break;

            case etFloat:
               move(inTarget.as(jtFloat), inSrc.as(jtFloat));
               break;

            case etString:
               add(sJitArg0, inSrc.getReg().as(jtPointer), inSrc.offset);
               if (isMemoryVal(inTarget))
               {
                  makeAddress(sJitTemp1,inTarget);
                  callNative( (void *)strToFloat, sJitArg0, sJitTemp1.as(jtPointer) );
               }
               else
               {
                  JitTemp temp(this,jtFloat);
                  makeAddress(sJitTemp1,temp);
                  callNative( (void *)strToFloat, sJitArg0, sJitTemp1.as(jtPointer) );
                  move(inTarget,temp);
               }
               break;

            default:
               setError("Bad float convert");
         }
      }
      else if (inToType==etInt)
      {
         switch(inSrcType)
         {
            case etFloat:
               // As Std.int: the hardware's conversion, and the runtime's rule for
               //  the results that may stand for a Float past the range. A target
               //  found through a scratch register would not survive the call, so
               //  it keeps the hardware's answer
               if (throughScratch(inTarget))
                  emit_fop1( SLJIT_CONV_S32_FROM_F64, inTarget.as(jtInt), inSrc.as(jtFloat) );
               else if (writeMoves(inTarget, inSrc))
               {
                  callNative( (void *)floatToInt, inSrc.as(jtFloat));
                  move(inTarget.as(jtInt), sJitReturnReg );
               }
               else
               {
                  emit_fop1( SLJIT_CONV_S32_FROM_F64, inTarget.as(jtInt), inSrc.as(jtFloat) );
                  std::vector<JumpId> maybe;
                  jumpIfMaybeUnconverted(inTarget, maybe);
                  JumpId done = jump();
                  for(int i=0;i<maybe.size();i++)
                     comeFrom(maybe[i]);
                  callNative( (void *)floatToInt, inSrc.as(jtFloat));
                  move(inTarget.as(jtInt), sJitReturnReg );
                  comeFrom(done);
               }
               break;

            case etObject:
               if (!throughScratch(inTarget))
               {
                  // An Int or a Float box gives its value in line, as __ToInt
                  //  does. Null and other objects take objToInt, and so does a
                  //  Float whose conversion may stand for one past an Int, where
                  //  __ToInt gives Std.int's Int. The box stays in sJitTemp0
                  JumpId isNull = 0;
                  JumpId notInt = 0;
                  genIntBoxCheck(inSrc, isNull, notInt);
                  move(inTarget.as(jtInt), sJitTemp0.star(jtInt, gIntBoxValueOffset));
                  JumpId doneInt = jump();
                  comeFrom(notInt);
                  JumpId notFloat = compare(cmpP_NOT_EQUAL, sJitTemp1.as(jtPointer), JitVal(gFloatBoxVTable), 0);
                  emit_fop1(SLJIT_CONV_S32_FROM_F64, sJitTemp1.as(jtInt), sJitTemp0.star(jtFloat, gFloatBoxValueOffset));
                  std::vector<JumpId> maybe;
                  jumpIfMaybeUnconverted(sJitTemp1, maybe);
                  move(inTarget.as(jtInt), sJitTemp1.as(jtInt));
                  JumpId doneFloat = jump();
                  comeFrom(isNull);
                  comeFrom(notFloat);
                  for(int i=0;i<maybe.size();i++)
                     comeFrom(maybe[i]);
                  callNative( (void *)objToInt, sJitTemp0.as(jtPointer));
                  move(inTarget.as(jtInt), sJitReturnReg );
                  comeFrom(doneInt);
                  comeFrom(doneFloat);
               }
               else
               {
                  callNative( (void *)objToInt, inSrc.as(jtPointer));
                  move(inTarget.as(jtInt), sJitReturnReg );
               }
               break;

            case etString:
               add(sJitArg0, inSrc.getReg().as(jtPointer), inSrc.offset);
               callNative( (void *)strToInt, sJitArg0);
               move(inTarget.as(jtInt), sJitReturnReg );
               break;

            default:
               setError("Bad int convert");
         }
      }
      else
      {
         setError("Convert not implemented");
      }
   }


   void genVariantValueTemp0(int inOffset, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      std::vector<JumpId> jumpDone;

      move(sJitTemp1, sJitTemp0.star(jtInt, inOffset + (int)offsetof(cpp::Variant,type) ) );
      switch(destType)
      {
         case etObject:
            {
               JumpId isObject = compare(cmpI_EQUAL, sJitTemp1.as(jtInt), (int)cpp::Variant::typeObject, 0);

               // Not object ...
               add( sJitArg0, sJitTemp0.as(jtPointer), inOffset );
               callNative( (void *)variantToObject, sJitArg0 );
               if (inDest!=sJitReturnReg)
                  move(inDest, sJitReturnReg.as(jtPointer));

               jumpDone.push_back( jump() );

               comeFrom(isObject);
               move( inDest, sJitTemp0.star(jtPointer, inOffset + (int)offsetof(cpp::Variant,valObject) ) );
            }
            break;
         case etString:
            {
            JumpId isString = compare(cmpI_EQUAL, sJitTemp1.as(jtInt), (int)cpp::Variant::typeString, 0);

            // Not string ...
            add( sJitArg0, sJitTemp0.as(jtPointer), inOffset );
            callNative( (void *)variantToString, sJitArg0, inDest.as(jtString) );
            jumpDone.push_back( jump() );

            comeFrom(isString);
            move( inDest.as(jtInt), sJitTemp0.star(jtInt, inOffset + (int)offsetof(cpp::Variant,valStringLen) ) );
            move( inDest.as(jtPointer) + StringOffset::Ptr, sJitTemp0.star(jtPointer, inOffset + (int)offsetof(cpp::Variant,valStringPtr) ) );
            }
            break;

         case etFloat:
            {
            JumpId isFloat = compare(cmpI_EQUAL, sJitTemp1.as(jtInt), (int)cpp::Variant::typeDouble, 0);

            JumpId notInt = compare(cmpI_NOT_EQUAL, sJitTemp1.as(jtInt), (int)cpp::Variant::typeInt, 0);
            // Is int...
            convert(  sJitTemp0.star(jtInt, inOffset + (int)offsetof(cpp::Variant,valInt) ), etInt, inDest, destType );
            jumpDone.push_back( jump() );

            comeFrom(notInt);
            // Not Int/Float ... The helper writes through a pointer, so a
            //  register gets the value from a temporary
            add( sJitArg0, sJitTemp0.as(jtPointer), inOffset );
            if (isMemoryVal(inDest))
               callNative( (void *)variantToFloat, sJitArg0, inDest.as(jtFloat) );
            else
            {
               JitTemp temp(this,jtFloat);
               callNative( (void *)variantToFloat, sJitArg0, temp );
               move( inDest.as(jtFloat), temp );
            }
            jumpDone.push_back( jump() );

            comeFrom(isFloat);
            move( inDest.as(jtFloat), sJitTemp0.star(jtFloat, inOffset + (int)offsetof(cpp::Variant,valDouble) ) );
            }
            break;

         case etInt:
            {
            JumpId isInt = compare(cmpI_EQUAL, sJitTemp1.as(jtInt), (int)cpp::Variant::typeInt, 0);

            // Not Int ...
            add( sJitArg0, sJitTemp0.as(jtPointer), inOffset );
            callNative( (void *)variantToInt, sJitArg0 );
            if (inDest!=sJitReturnReg)
                move(inDest, sJitReturnReg.as(jtInt));
            jumpDone.push_back( jump() );

            comeFrom(isInt);
            move( inDest.as(jtInt), sJitTemp0.star(jtInt, inOffset + (int)offsetof(cpp::Variant,valInt) ) );
            }
            break;

         default: ;
      }

      for(int j=0;j<jumpDone.size();j++)
         comeFrom(jumpDone[j]);
   }



   void convertResult(ExprType inSrcType, const JitVal &inTarget, ExprType inToType) HXCPP_OVERRIDE
   {
      if (inSrcType!=etVoid && inSrcType!=etNull && inToType!=etVoid && inToType!=etNull)
      {
         convert( JitFramePos(frameSize, getJitType(inSrcType)), inSrcType, inTarget, inToType);
      }
   }


   void convertReturnReg(ExprType inSrcType, const JitVal &inTarget, ExprType inToType, bool asBool = false) HXCPP_OVERRIDE
   {
      if (inSrcType!=etVoid && inSrcType!=etNull && inToType!=etVoid && inToType!=etNull)
      {
         convert( sJitReturnReg, inSrcType, inTarget, inToType, asBool);
      }
   }

   void returnNull(const JitVal &inTarget, ExprType inToType) HXCPP_OVERRIDE
   {
      switch(inToType)
      {
         case etObject:
            move(inTarget.as(jtPointer), (void *)0);
            break;
         case etString:
            {
            move(inTarget.as(jtInt), (int)0);
            move(inTarget.as(jtPointer) + StringOffset::Ptr, (void *)0);
            }
            break;
         case etInt:
            move(inTarget.as(jtInt), (int)0);
            break;
         case etFloat:
            move(sJitTemp0, JitVal((void *)&sZero) );
            move(inTarget.as(jtFloat), sJitTemp0.star(etFloat) );
            break;
         case etVoid:
         case etNull:
            break;
      }
   }


   void traceObject(const char *inLabel, const JitVal &inObj) HXCPP_OVERRIDE
   {
      callNative( (void *)my_trace_obj_func, JitVal((void *)inLabel), inObj);
   }
   void tracePointer(const char *inLabel, const JitVal &inPtr) HXCPP_OVERRIDE
   {
      callNative( (void *)my_trace_ptr_func, JitVal((void *)inLabel), inPtr);
   }
   void traceInt(const char *inLabel, const JitVal &inValue) HXCPP_OVERRIDE
   {
      callNative( (void *)my_trace_int_func, JitVal((void *)inLabel), inValue);
   }
   void traceFloat(const char *inLabel, const JitVal &inValue) HXCPP_OVERRIDE
   {
      if (isMemoryVal(inValue))
      {
         makeAddress(sJitArg1,inValue);
         callNative( (void *)my_trace_float_func, (void *)inLabel, sJitArg1);
      }
      else
      {
         JitTemp tmp(this,etFloat);
         move(tmp,inValue);
         makeAddress(sJitArg1,tmp);
         callNative( (void *)my_trace_float_func, (void *)inLabel,sJitArg1);
      }
   }

   void trace(const char *inText) HXCPP_OVERRIDE
   {
      callNative( (void *)my_trace_func, JitVal( (void *)inText ));
   }
   void traceStrings(const char *inS0,const char *inS1) HXCPP_OVERRIDE
   {
      callNative( (void *)my_trace_strings, JitVal( (void *)inS0 ), JitVal( (void *)inS1 ));
   }
   void traceString(const char *inLabel, const JitVal &inValue) HXCPP_OVERRIDE
   {
      callNative( (void *)my_trace_string, JitVal( (void *)inLabel ), inValue );
   }

   void negate(const JitVal &inDest, const JitVal &inSrc) HXCPP_OVERRIDE
   {
      if (inSrc.type==jtFloat)
      {
         emit_fop1(SLJIT_NEG_F64, inDest, inSrc);
      }
      else
      {
         emit_op2(SLJIT_SUB32, inDest, JitVal(0), inSrc);
      }
   }


   void add(const JitVal &inDest, const JitVal &v0, const JitVal &v1 ) HXCPP_OVERRIDE
   {
      if (v0.type==jtFloat)
      {
         emit_fop2(SLJIT_ADD_F64, inDest, v0, v1);
      }
      else if (v0.reg0==sLocalReg && v0.position==jposRegister)
      {
         sljit_s32 tDest = getTarget(inDest);
         sljit_s32 t0 = getTarget(v0);
         sljit_s32 t1 = getTarget(v1);
         if (compiler)
            sljit_get_local_base(compiler, tDest, getData(inDest), v1.offset );
      }
      else if (v0.type==jtPointer)
      {
         emit_op2(SLJIT_ADD, inDest, v0, v1);
      }
      else
      {
         emit_op2(SLJIT_ADD32, inDest, v0, v1);
      }
   }


   void bitNot(const JitVal &inDest, const JitVal &v0) HXCPP_OVERRIDE
   {
      emit_op2(SLJIT_XOR32, inDest, v0, JitVal(-1));
   }

   void bitOp(BitOp inOp, const JitVal &inDest, const JitVal &v0, const JitVal &v1 ) HXCPP_OVERRIDE
   {
      switch(inOp)
      {
         case bitOpAnd:
            emit_op2(SLJIT_AND32, inDest, v0, v1);
            break;
         case bitOpOr:
            emit_op2(SLJIT_OR32, inDest, v0, v1);
            break;
         case bitOpXOr:
            emit_op2(SLJIT_XOR32, inDest, v0, v1);
            break;
         case bitOpUSR:
            emit_op2(SLJIT_LSHR32, inDest, v0, v1);
            break;
         case bitOpShiftL:
            emit_op2(SLJIT_SHL32, inDest, v0, v1);
            break;
         case bitOpShiftR:
            emit_op2(SLJIT_ASHR32, inDest, v0, v1);
            break;
      }
   }

   void mult(const JitVal &inDest, const JitVal &v0, const JitVal &v1, bool asFloat ) HXCPP_OVERRIDE
   {
      sljit_s32 tDest = getTarget(inDest);
      sljit_s32 t0 = getTarget(v0);
      sljit_s32 t1 = getTarget(v1);
      bool isFloat = v0.type==jtFloat;

      if (asFloat != isFloat)
      {
         if (isFloat)
         {
            emit_fop2(SLJIT_MUL_F64, sJitTempF0, v0, v1 );
            convert( sJitTempF0, etFloat, inDest, etInt );
         }
         else
         {
            emit_op2(SLJIT_MUL32, sJitTemp0, v0.as(jtInt), v1.as(jtInt) );
            convert( sJitTemp0, etInt, inDest, etFloat );
         }
      }
      else
      {
         if (isFloat)
         {
            emit_fop2(SLJIT_MUL_F64, inDest, v0, v1 );
         }
         else
            emit_op2(SLJIT_MUL32, inDest, v0, v1 );
      }
   }

   void sub(const JitVal &inDest, const JitVal &v0, const JitVal &v1, bool asFloat ) HXCPP_OVERRIDE
   {
      sljit_s32 tDest = getTarget(inDest);
      sljit_s32 t0 = getTarget(v0);
      sljit_s32 t1 = getTarget(v1);
      bool isFloat = v0.type==jtFloat;

      if (asFloat != isFloat)
      {
         if (isFloat)
         {
            emit_fop2(SLJIT_SUB_F64, sJitTempF0, v0, v1 );
            convert( sJitTempF0, etFloat, inDest, etInt );
         }
         else
         {
            emit_op2(SLJIT_SUB32, sJitTemp0, v0.as(jtInt), v1.as(jtInt) );
            convert( sJitTemp0, etInt, inDest, etFloat );
         }
      }
      else
      {
         if (isFloat)
            emit_fop2(SLJIT_SUB_F64, inDest, v0, v1 );
         else
            emit_op2(SLJIT_SUB32, inDest, v0.as(jtInt), v1.as(jtInt) );
      }

   }

   void fdiv(const JitVal &inDest, const JitVal &v0, const JitVal &v1) HXCPP_OVERRIDE
   {
      emit_fop2(SLJIT_DIV_F64, inDest, v0, v1 );
   }

   void divmod() HXCPP_OVERRIDE
   {
      if (sJitTemp1.reg0>=maxTempCount)
         maxTempCount = sJitTemp1.reg0;
      if (compiler)
         sljit_emit_op0(compiler,SLJIT_DIVMOD_S32);
   }


   void call(const JitVal &func,const JitVal &inArg0) HXCPP_OVERRIDE
   {
      move(sJitArg0,inArg0);
      sljit_s32 t = getTarget(func);
      emit_icall(SLJIT_ARGS1(W, P), t, getData(func));
   }

   void callNativeArgs(void *func, int inArgTypes, int inIntArgs, int inFloatArgs) HXCPP_OVERRIDE
   {
      makesNativeCalls = true;
      if (maxTempCount<inIntArgs)
         maxTempCount = inIntArgs;
      if (maxTempCount<1)
         maxTempCount = 1;
      int floats = inFloatArgs;
      if ((inArgTypes & ((1<<SLJIT_ARG_SHIFT)-1))==SLJIT_ARG_TYPE_F64 && floats<1)
         floats = 1;
      if (maxFTempCount<floats)
         maxFTempCount = floats;
      if (compiler)
         emit_call_native(func, inArgTypes);
   }

   void callNative(void *func) HXCPP_OVERRIDE
   {
      makesNativeCalls = true;
      if (maxTempCount<1)
         maxTempCount =1;
      if (compiler)
      {
         emit_call_native(func, SLJIT_ARGS1(W, P));
      }
   }
   void callNative(void *func, const JitVal &inArg0) HXCPP_OVERRIDE
   {
      makesNativeCalls = true;
      if (maxTempCount<1)
         maxTempCount =1;
      int restoreLocal = -1;

      if (inArg0.type==jtFloat || inArg0.type==jtString)
      {
         if (isMemoryVal(inArg0))
            add( sJitArg0, inArg0.getReg().as(jtPointer), inArg0.offset);
         else
         {
            // Each temporary is freed after the call, from the first
            if (restoreLocal<0)
               restoreLocal = localSize;
            JitLocalPos temp(allocTemp(jtFloat),jtFloat);
            move( temp, inArg0 );
            add(sJitArg0, temp.getReg().as(jtPointer), temp.offset);
         }
      }
      else
         move( sJitArg0, inArg0);

      if (compiler)
         emit_call_native(func, SLJIT_ARGS1(W, P));

      if (restoreLocal>=0)
         localSize = restoreLocal;
   }
   void callNative(void *func, const JitVal &inArg0, const JitVal &inArg1) HXCPP_OVERRIDE
   {
      makesNativeCalls = true;
      if (maxTempCount<2)
         maxTempCount =2;

      int restoreLocal = -1;

      if (inArg0.type==jtFloat || inArg0.type==jtString)
      {
         if (isMemoryVal(inArg0))
            add( sJitArg0, inArg0.getReg().as(jtPointer), inArg0.offset);
         else
         {
            if (inArg0.type==jtString)
            {
               setError("Passing string value in register error");
            }

            // Each temporary is freed after the call, from the first
            if (restoreLocal<0)
               restoreLocal = localSize;
            JitLocalPos temp(allocTemp(jtFloat),jtFloat);
            move( temp, inArg0 );
            add(sJitArg0, temp.getReg().as(jtPointer), temp.offset);
         }
      }
      else
         move( sJitArg0, inArg0);



      if (inArg1.type==jtFloat || inArg1.type==jtString)
      {
         if (isMemoryVal(inArg1))
	 {
            add( sJitArg1, inArg1.getReg().as(jtPointer), inArg1.offset);
	 }
         else
         {
            if (inArg1.type==jtString)
            {
               setError("Passing string value in register error");
            }
            // Each temporary is freed after the call, from the first
            if (restoreLocal<0)
               restoreLocal = localSize;
            JitLocalPos temp(allocTemp(jtFloat),jtFloat);
            move( temp, inArg1 );
            add(sJitArg1, temp.getReg().as(jtPointer), temp.offset);
         }
      }
      else
         move( sJitArg1, inArg1);



      if (compiler)
         emit_call_native(func, SLJIT_ARGS2(W, P, P));

      if (restoreLocal>=0)
         localSize = restoreLocal;

   }

   void callNative(void *func, const JitVal &inArg0, const JitVal &inArg1, const JitVal &inArg2) HXCPP_OVERRIDE
   {
      makesNativeCalls = true;
      if (maxTempCount<3)
         maxTempCount =3;
      int restoreLocal = -1;

      if (inArg0.type==jtFloat || inArg0.type==jtString)
      {
         if (isMemoryVal(inArg0))
            add( sJitArg0, inArg0.getReg().as(jtPointer), inArg0.offset);
         else
         {
            if (inArg0.type==jtString)
            {
               setError("Passing string value in register error");
            }

            // Each temporary is freed after the call, from the first
            if (restoreLocal<0)
               restoreLocal = localSize;
            JitLocalPos temp(allocTemp(jtFloat),jtFloat);
            move( temp, inArg0 );
            add(sJitArg0, temp.getReg().as(jtPointer), temp.offset);
         }
      }
      else
         move( sJitArg0, inArg0);



      if (inArg1.type==jtFloat || inArg1.type==jtString)
      {
         if (isMemoryVal(inArg1))
            add( sJitArg1, inArg1.getReg().as(jtPointer), inArg1.offset);
         else
         {
            if (inArg1.type==jtString)
            {
               setError("Passing string value in register error");
            }
            // Each temporary is freed after the call, from the first
            if (restoreLocal<0)
               restoreLocal = localSize;
            JitLocalPos temp(allocTemp(jtFloat),jtFloat);
            move( temp, inArg1 );
            add(sJitArg1, temp.getReg().as(jtPointer), temp.offset);
         }
      }
      else
         move( sJitArg1, inArg1);



      if (inArg2.type==jtFloat || inArg2.type==jtString)
      {
         if (isMemoryVal(inArg2))
            add( sJitArg2, inArg2.getReg().as(jtPointer), inArg2.offset);
         else
         {
            if (inArg2.type==jtString)
            {
               setError("Passing string value in register error");
            }
            // Each temporary is freed after the call, from the first
            if (restoreLocal<0)
               restoreLocal = localSize;
            JitLocalPos temp(allocTemp(jtFloat),jtFloat);
            move( temp, inArg2 );
            add(sJitArg2, temp.getReg().as(jtPointer), temp.offset);
         }
      }
      else
         move( sJitArg2, inArg2);




      if (compiler)
      {
         emit_call_native(func, SLJIT_ARGS3(W, P, P, P));
      }

      if (restoreLocal>=0)
         localSize = restoreLocal;
   }

   void checkException() HXCPP_OVERRIDE
   {
      JumpId onException = compare( cmpP_NOT_ZERO,sJitCtx.star(jtPointer, offsetof(hx::StackContext,exception)),(void *)0, 0 );
      if (catching)
         catching->push_back( onException );
      else
         uncaught.push( onException );

   }


   void addThrow() HXCPP_OVERRIDE
   {
      if (catching)
         catching->push_back( jump() );
      else
         uncaught.push( jump() );
   }

   ThrowList *pushCatching(ThrowList *inList) HXCPP_OVERRIDE
   {
      ThrowList *oldList = catching;
      catching = inList;
      return oldList;
   }
   void popCatching(ThrowList *inList) HXCPP_OVERRIDE
   {
      catching = inList;
   }

};

void CppiaCompiler::freeCompiled(CppiaFunc inFunc)
{
   // The allocator keeps its free list inside the executable chunks
   JitWritable writable;
   sljit_free_code((void *)inFunc, NULL);
}

// inSize bytes from inFrom+inFromOffset to inTo+inToOffset, a word at a time and
//  then the 4 bytes past the words, through R0. Captures and frame slots can sit
//  at any multiple of 4
static void genRunEntryCopy(struct sljit_compiler *c, sljit_s32 inFrom, sljit_sw inFromOffset,
                            sljit_s32 inTo, sljit_sw inToOffset, int inSize)
{
   int done = 0;
   for(; done+(int)sizeof(sljit_sw)<=inSize; done+=(int)sizeof(sljit_sw))
   {
      sljit_emit_op1(c, SLJIT_MOV, SLJIT_R0, 0, SLJIT_MEM1(inFrom), inFromOffset+done);
      sljit_emit_op1(c, SLJIT_MOV, SLJIT_MEM1(inTo), inToOffset+done, SLJIT_R0, 0);
   }
   if (done+4<=inSize)
   {
      sljit_emit_op1(c, SLJIT_MOV32, SLJIT_R0, 0, SLJIT_MEM1(inFrom), inFromOffset+done);
      sljit_emit_op1(c, SLJIT_MOV32, SLJIT_MEM1(inTo), inToOffset+done, SLJIT_R0, 0);
   }
}

// this and the captured variables from the closure in R1, as enterFrame copies
//  them, then the arguments from where the typed call pushed them, in R2, to the
//  frame in inFrame. R1 is free for a String's pointer once the captures are
//  copied. R3 is virtual on x86-32, so it cannot address memory
static void genRunEntryTakeArgs(struct sljit_compiler *c, const JitRunEntryPlan &inPlan, sljit_s32 inFrame)
{
   typedef JitRunEntryPlan Plan;
   genRunEntryCopy(c, SLJIT_R1, inPlan.thisFrom, inFrame, 0, (int)sizeof(hx::Object *));
   for(size_t i=0; i<inPlan.captures.size(); i++)
   {
      const Plan::Copy &copy = inPlan.captures[i];
      genRunEntryCopy(c, SLJIT_R1, copy.from, inFrame, copy.to, copy.size);
   }

   for(size_t a=0; a<inPlan.argKinds.size(); a++)
   {
      sljit_sw from = (sljit_sw)(a*sizeof(hx::TypedCallArg));
      sljit_sw to = inPlan.argPos[a];
      switch(inPlan.argKinds[a])
      {
         case hx::typedCallInt:
            sljit_emit_op1(c, SLJIT_MOV32, SLJIT_R0, 0, SLJIT_MEM1(SLJIT_R2), from);
            sljit_emit_op1(c, SLJIT_MOV32, SLJIT_MEM1(inFrame), to, SLJIT_R0, 0);
            break;
         case hx::typedCallBool:
            sljit_emit_op1(c, SLJIT_MOV_U8, SLJIT_R0, 0, SLJIT_MEM1(SLJIT_R2), from);
            sljit_emit_op1(c, SLJIT_MOV32, SLJIT_MEM1(inFrame), to, SLJIT_R0, 0);
            break;
         case hx::typedCallFloat:
            genRunEntryCopy(c, SLJIT_R2, from, inFrame, to, (int)sizeof(Float));
            break;
         case hx::typedCallString:
            sljit_emit_op1(c, SLJIT_MOV, SLJIT_R1, 0, SLJIT_MEM1(SLJIT_R2), from);
            genRunEntryCopy(c, SLJIT_R1, 0, inFrame, to, (int)sizeof(String));
            break;
         default:
            genRunEntryCopy(c, SLJIT_R2, from, inFrame, to, (int)sizeof(hx::Object *));
      }
   }
}

// The result the function left at the frame in inFrame, written to where the
//  pointer at inResult, inResultOffset points, through R0 and R1
static void genRunEntryResult(struct sljit_compiler *c, const JitRunEntryPlan &inPlan, sljit_s32 inFrame,
                              sljit_s32 inResult, sljit_sw inResultOffset)
{
   typedef JitRunEntryPlan Plan;
   switch(inPlan.resultHow)
   {
      case Plan::resultNone:
         return;
      case Plan::resultBox:
         sljit_emit_op1(c, SLJIT_MOV, SLJIT_R0, 0, SLJIT_IMM, (sljit_sw)inPlan.function);
         sljit_emit_op1(c, SLJIT_MOV, SLJIT_R1, 0, inFrame, 0);
         sljit_emit_icall(c, SLJIT_CALL, SLJIT_ARGS2(P, P, P), SLJIT_IMM, SLJIT_FUNC_ADDR(inPlan.boxResult));
         sljit_emit_op1(c, SLJIT_MOV, SLJIT_R1, 0, inResult, inResultOffset);
         sljit_emit_op1(c, SLJIT_MOV, SLJIT_MEM1(SLJIT_R1), 0, SLJIT_R0, 0);
         return;
      default: ;
   }

   sljit_emit_op1(c, SLJIT_MOV, SLJIT_R1, 0, inResult, inResultOffset);
   switch(inPlan.resultHow)
   {
      case Plan::resultInt:
         sljit_emit_op1(c, SLJIT_MOV32, SLJIT_R0, 0, SLJIT_MEM1(inFrame), 0);
         sljit_emit_op1(c, SLJIT_MOV32, SLJIT_MEM1(SLJIT_R1), 0, SLJIT_R0, 0);
         break;
      case Plan::resultIntOfBool:
      case Plan::resultBoolOfInt:
         sljit_emit_op2u(c, SLJIT_SUB32 | SLJIT_SET_Z, SLJIT_MEM1(inFrame), 0, SLJIT_IMM, 0);
         sljit_emit_op_flags(c, SLJIT_MOV32, SLJIT_R0, 0, SLJIT_NOT_ZERO);
         if (inPlan.resultHow==Plan::resultBoolOfInt)
            sljit_emit_op1(c, SLJIT_MOV_U8, SLJIT_MEM1(SLJIT_R1), 0, SLJIT_R0, 0);
         else
            sljit_emit_op1(c, SLJIT_MOV32, SLJIT_MEM1(SLJIT_R1), 0, SLJIT_R0, 0);
         break;
      case Plan::resultCopy:
         genRunEntryCopy(c, inFrame, 0, SLJIT_R1, 0, inPlan.resultSize);
         break;
      default: ;
   }
}

void *CppiaCompiler::genRunEntry(const JitRunEntryPlan &inPlan)
{
   typedef JitRunEntryPlan Plan;
   struct sljit_compiler *c = sljit_create_compiler(NULL);
   if (!c)
      return 0;

   // The context in S0 and where the result goes in S1, the closure in R1 and the
   //  arguments in R2. The frame, where the context's pointer is, goes in S2, and
   //  the context's frame, which the call puts back, in S3
   sljit_emit_enter(c, 0, SLJIT_ARGS4(32, P, P_R, P_R, P), 3, 4, 0);
   sljit_emit_op1(c, SLJIT_MOV, SLJIT_S2, 0, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,pointer));

   // A frame past the end of the stack is the typed call's to make
   sljit_emit_op2(c, SLJIT_ADD, SLJIT_R0, 0, SLJIT_S2, 0, SLJIT_IMM, inPlan.stackSize);
   struct sljit_jump *deep = sljit_emit_cmp(c, SLJIT_GREATER, SLJIT_R0, 0, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,stackEnd));

   sljit_emit_op1(c, SLJIT_MOV, SLJIT_S3, 0, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,frame));

   genRunEntryTakeArgs(c, inPlan, SLJIT_S2);

   sljit_emit_op1(c, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,frame), SLJIT_S2, 0);
   sljit_emit_op2(c, SLJIT_ADD, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,pointer), SLJIT_S2, 0, SLJIT_IMM, inPlan.argsEnd);
   sljit_emit_op1(c, SLJIT_MOV, SLJIT_R0, 0, SLJIT_S0, 0);
   sljit_emit_icall(c, SLJIT_CALL, SLJIT_ARGS1V(P), SLJIT_IMM, (sljit_sw)inPlan.code);

   struct sljit_jump *threw = sljit_emit_cmp(c, SLJIT_NOT_EQUAL, SLJIT_MEM1(SLJIT_S0), offsetof(hx::StackContext,exception), SLJIT_IMM, 0);

   // The result, which the function left at the frame
   genRunEntryResult(c, inPlan, SLJIT_S2, SLJIT_S1, 0);
   sljit_emit_op1(c, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,pointer), SLJIT_S2, 0);
   sljit_emit_op1(c, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,frame), SLJIT_S3, 0);
   sljit_emit_return(c, SLJIT_MOV32, SLJIT_IMM, 0);

   // An exception stays in the context for the typed call to throw
   sljit_set_label(threw, sljit_emit_label(c));
   sljit_emit_op1(c, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,pointer), SLJIT_S2, 0);
   sljit_emit_op1(c, SLJIT_MOV, SLJIT_MEM1(SLJIT_S0), offsetof(CppiaCtx,frame), SLJIT_S3, 0);
   sljit_emit_return(c, SLJIT_MOV32, SLJIT_IMM, 2);

   sljit_set_label(deep, sljit_emit_label(c));
   sljit_emit_return(c, SLJIT_MOV32, SLJIT_IMM, 1);

   void *entry;
   {
      JitWritable writable;
      entry = sljit_generate_code(c, 0, NULL);
   }
   sljit_free_compiler(c);
   return entry;
}

CppiaCompiler *CppiaCompiler::create(int inFrameSize)
{
   return new CppiaJitCompiler(inFrameSize);
}


}

