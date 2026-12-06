#ifndef HX_CPPIA_COMPILER_H_INCLUDED
#define HX_CPPIA_COMPILER_H_INCLUDED

#if HXCPP_ARMV5
  // sljit's oldest ARM back end is ARMv6. It is built so that this compiles,
  // and canRun says no, so scripts run in the interpreter
  #define SLJIT_CONFIG_ARM_V6 1
  #define HX_JIT_CPU_UNSUPPORTED "ARMv5"
#elif HXCPP_ARMV7
  #define SLJIT_CONFIG_ARM_V7 1
#elif HXCPP_ARM64
  #define SLJIT_CONFIG_ARM_64 1
#else
   #ifdef HXCPP_M64
      #define SLJIT_CONFIG_X86_64 1
   #else
      // sljit keeps x86-32 frames 16-byte aligned at every call, as the
      // System V i386 ABI wants, and calls with cdecl
      #define SLJIT_CONFIG_X86_32 1
   #endif
#endif

#define SLJIT_UTIL_STACK 0

#include "sljit_src/sljitLir.h"
#include <vector>
#include <exception>


// Native code that jitted code calls must not throw past it: jitted frames have
// no unwind information, so an exception left uncaught here ends the process.
// A const char * or std::exception becomes a String, as the interpreter's
// Module.boot and run make it.
#define TRY_NATIVE try {
#define CATCH_NATIVE } catch(Dynamic e) {  CppiaCtx::getCurrent()->exception = hx::toPendingException(e.mPtr); } \
   catch(const char *e) { CppiaCtx::getCurrent()->exception = Dynamic(String(e)).mPtr; } \
   catch(const std::exception &e) { CppiaCtx::getCurrent()->exception = Dynamic(String(e.what())).mPtr; }


extern "C" struct sljit_jump;
extern "C" struct sljit_label;

namespace hx
{

enum JitPosition
{
   jposDontCare,
   jposCtx,
   jposFrame,
   jposLocal,
   jposThis,
   jposRegister,
   jposStar,
   jposStarReg,
   jposPointerVal,
   jposIntVal,
   //jposFloatVal,
   // Memory at the address in pVal
   jposAbsolute,
};

enum JitType
{
  jtAny,
  jtPointer,
  jtString,
  jtFloat,
  jtFloat32,
  jtInt,
  jtByte,
  jtShort,
  jtVoid,
  jtUnknown,
};


JitType getJitType(ExprType inType);
int getJitTypeSize(JitType inType);


struct JitStringMultiArg
{
   int length;
   const HX_CHAR *__s;
};

// double-aligned
union JitMultiArg
{
   int        ival;
   double     dval;
   hx::Object *obj;
   JitStringMultiArg sval;
};

struct JitVal
{
   JitPosition    position;
   JitType        type;
   union
   {
     struct
     {
        int offset;
        unsigned short reg0;
        unsigned short reg1;
     };
     void   *pVal;
     double dVal;
     int    iVal;
   };

   JitVal(JitType inType=jtVoid, size_t inOffset=0, JitPosition inPosition=jposDontCare,int inReg0=0, int inReg1=0)
   { 
      position = inPosition;
      type = inType;
      offset = (int)inOffset;
      reg0 = inReg0;
      reg1 = inReg1;
   }
   JitVal(int inValue)
   {
      offset = 0;
      reg0 = 0;
      reg1 = 0;
      position = jposIntVal;
      type = jtInt;
      iVal = inValue;
   }
   /*
   JitVal(double inValue)
   {
      offset = 0;
      reg0 = 0;
      reg1 = 0;
      position = jposFloatVal;
      type = jtFloat;
      dVal = inValue;
   }
   */
   JitVal(void *inValue)
   {
      offset = 0;
      reg0 = 0;
      reg1 = 0;
      position = jposPointerVal;
      type = jtPointer;
      pVal = inValue;
   }

   bool uses(int reg) const
   {
      return ( (position==jposRegister || position==jposStar || position==jposStar || position==jposStarReg) && reg==reg0 ) ||
             ( position==jposStarReg && reg==reg1 );
   }

   JitVal operator +(size_t inDiff) const { return JitVal(type, offset+inDiff, position, reg0, reg1); }
   JitVal as(JitType type) const { return JitVal(type, offset, position, reg0, reg1); }
   bool valid() const { return type!=jtVoid; }

   bool operator==(const JitVal &inOther) const
   {
      return position==inOther.position && type==inOther.type && offset==inOther.offset && reg0==inOther.reg0 && reg1==inOther.reg1; 
   }
   bool operator!=(const JitVal &inOther) const { return !(*this == inOther); }

   JitVal getReg() const { return JitVal(jtPointer, 0, jposRegister, reg0, reg1); }


   private:
      JitVal(const JitType &);
      JitVal(const ExprType &);
};

struct JitReg : public JitVal
{
   JitReg(int inReg, JitType inType=jtAny) : JitVal(inType, 0, jposRegister, inReg, 0) { }

   JitVal star(JitType inType=jtPointer, int inOffset=0) { return JitVal(inType, inOffset, jposStar, reg0, reg1); }
   JitVal star(ExprType inType, int inOffset=0) { return JitVal(getJitType(inType), inOffset, jposStar, reg0, reg1); }
   JitVal atReg(JitReg inReg, int inShift=0, JitType inType=jtAny) {
      return JitVal(inType, inShift, jposStarReg, reg0, inReg.reg0);
   }
};


extern int sFrameReg;
struct JitFramePos : public JitVal
{
   JitFramePos(int inOffset, JitType inType=jtPointer) : JitVal(inType, inOffset, jposFrame, sFrameReg) { }
   JitFramePos(int inOffset, ExprType inType) : JitVal(getJitType(inType), inOffset, jposFrame, sFrameReg) { }
};

extern int sLocalReg;
struct JitLocalPos : public JitVal
{
   JitLocalPos(int inOffset, JitType inType=jtPointer) : JitVal(inType, inOffset, jposLocal, sLocalReg) { }
};

extern int sThisReg;
struct JitThisPos : public JitVal
{
   JitThisPos(int inOffset, JitType inType=jtPointer) : JitVal(inType, inOffset, jposThis, sThisReg) { }
};

// A value at a fixed address, such as a constant's, read in place
struct JitAbsolutePos : public JitVal
{
   JitAbsolutePos(const void *inAddress, JitType inType) : JitVal(inType, 0, jposAbsolute)
   {
      pVal = (void *)inAddress;
   }
};


enum JitCompare
{
   // Pointer compare / String compare
   cmpP_EQUAL =             0,
   cmpP_ZERO =              0,
   cmpP_NOT_EQUAL =         1,
   cmpP_NOT_ZERO =          1,

   cmpP_LESS =              2,
   cmpP_GREATER_EQUAL =     3,
   cmpP_GREATER =           4,
   cmpP_LESS_EQUAL =        5,
   cmpP_SIG_LESS =          6,
   cmpP_SIG_GREATER_EQUAL = 7,
   cmpP_SIG_GREATER =       8,
   cmpP_SIG_LESS_EQUAL =    9,

   cmpP_OVERFLOW =          10,
   cmpP_NOT_OVERFLOW =      11,


   // Integer compares
   cmpI_EQUAL =             0 | 0x100,
   cmpI_ZERO =              0 | 0x100,
   cmpI_NOT_EQUAL =         1 | 0x100,
   cmpI_NOT_ZERO =          1 | 0x100,

   cmpI_LESS =              2 | 0x100,
   cmpI_GREATER_EQUAL =     3 | 0x100,
   cmpI_GREATER =           4 | 0x100,
   cmpI_LESS_EQUAL =        5 | 0x100,
   cmpI_SIG_LESS =          6 | 0x100,
   cmpI_SIG_GREATER_EQUAL = 7 | 0x100,
   cmpI_SIG_GREATER =       8 | 0x100,
   cmpI_SIG_LESS_EQUAL =    9 | 0x100,

   cmpI_OVERFLOW =          10 | 0x100,
   cmpI_NOT_OVERFLOW =      11 | 0x100,

   /* Floating point comparison types - double. */
   cmpD_EQUAL =             16,
   cmpD_NOT_EQUAL =         17,
   cmpD_LESS =              18,
   cmpD_GREATER_EQUAL =     19,
   cmpD_GREATER =           20,
   cmpD_LESS_EQUAL =        21,
   cmpD_UNORDERED =         22,
   cmpD_ORDERED =           23,

   /* Floating point comparison types - single. */
   cmpS_EQUAL =             16 | 0x100,
   cmpS_NOT_EQUAL =         17 | 0x100,
   cmpS_LESS =              18 | 0x100,
   cmpS_GREATER_EQUAL =     19 | 0x100,
   cmpS_GREATER =           20 | 0x100,
   cmpS_LESS_EQUAL =        21 | 0x100,
   cmpS_UNORDERED =         22 | 0x100,
   cmpS_ORDERED =           23 | 0x100,

};

enum BitOp
{
   bitOpAnd,
   bitOpOr,
   bitOpXOr,
   bitOpUSR,
   bitOpShiftL,
   bitOpShiftR,
};

bool isMemoryVal(const JitVal &inVal);

extern JitReg sJitFrame;
extern JitReg sJitThis;

extern JitReg sJitTemp0;
extern JitReg sJitTemp1;
extern JitReg sJitTemp2;

extern JitReg sJitTempF0;
extern JitReg sJitTempF1;
extern JitReg sJitTempF2;

extern JitReg sJitReturnReg;
extern JitReg sJitArg0;
extern JitReg sJitArg1;
extern JitReg sJitArg2;
extern JitReg sJitCtx;
extern JitVal sJitCtxPointer;
extern JitVal sJitCtxFrame;

typedef sljit_label *LabelId;
typedef sljit_jump  *JumpId;

typedef void (SLJIT_FUNC *CppiaFunc)(CppiaCtx *inCtx);
typedef void (*OnReturnFunc)(class CppiaCompiler *inCompiler, int stackSize);

typedef std::vector<JumpId> ThrowList;

// What a compiled entry for typed calls from host code (hx::ScriptClosureRunEntry)
//  does for one function and one set of argument and result kinds: what the typed
//  call does in C++, with every position known
struct JitRunEntryPlan
{
   // A copy of size bytes, from an offset in the closure to one in the frame
   struct Copy
   {
      int from;
      int to;
      int size;
   };
   enum ResultHow
   {
      resultNone,
      resultInt,
      // An Int that is 1 for any value but 0, as an int or as a bool
      resultIntOfBool,
      resultBoolOfInt,
      // resultSize bytes as they are
      resultCopy,
      // Boxed by boxResult(function, the frame), which gives the object
      resultBox,
   };

   // The function's compiled code, which genRunEntry's entry calls
   CppiaFunc code;
   int stackSize;
   // The kinds of the arguments, hx::TypedCallKind values, and where each goes
   std::vector<int> argKinds;
   std::vector<int> argPos;
   // Where the pointer goes for the call: past the arguments
   int argsEnd;
   // this, which goes to the frame's first slot, and the captured variables
   int thisFrom;
   std::vector<Copy> captures;
   ResultHow resultHow;
   int resultSize;
   void *boxResult;
   void *function;
};


class CppiaCompiler
{
public:
   static CppiaCompiler *create(int inFrameSize);
   virtual ~CppiaCompiler() { }

   static void freeCompiled(CppiaFunc inFunc);
   // The entry of inPlan, an hx::ScriptClosureRunEntry, or null where the JIT
   //  cannot make it. freeCompiled frees it
   static void *genRunEntry(const JitRunEntryPlan &inPlan);
   // Whether the JIT can get executable memory here, found once by trying
   static bool canRun();
   // Says once, when the JIT is enabled but cannot run, that scripts are interpreted
   static void reportCannotRun();

   virtual void setError(const char *inError) = 0;
   virtual void crash() = 0;

   virtual int getCurrentFrameSize() = 0;
   virtual void restoreFrameSize(int inSize) = 0;
   virtual void addFrame(ExprType inType) = 0;
   virtual void freeTempSize(int inSize) = 0;
   virtual int  allocTempSize(int size) = 0;
   virtual int  allocTemp(JitType inType) = 0;
   virtual void freeTemp(JitType inType) = 0;

   virtual JitVal  addLocal(const char *inName, JitType inType) = 0;
   virtual JitVal functionArg(int inIndex) = 0;

   // A function's own Int or Float local, at inStackPos in its frame, that can
   //  live in a saved register instead, declared before the first pass
   virtual void declareLocal(int inStackPos, JitType inType) = 0;
   // Where the local at inStackPos is: its frame slot, or the register it was
   //  given. The first pass counts each use, inWrite when the code writes it
   virtual JitVal local(int inStackPos, JitType inType, bool inWrite=false) = 0;
   // How many times the code generated so far writes the local at inStackPos
   virtual int  localWrites(int inStackPos) = 0;
   // How many times it writes any local of the function
   virtual int  localWrites() = 0;
   // Whether this is the first pass, which counts the uses of the locals
   virtual bool countingLocals() = 0;
   // The uses in a loop weigh more
   virtual void beginLoop() = 0;
   virtual void endLoop() = 0;
   // After the first pass, gives registers to the locals used most. When it
   //  gives any, the code is measured again as it will be generated
   virtual bool chooseLocalRegisters() = 0;

   
   virtual void convert(const JitVal &inSrc, ExprType inSrcType, const JitVal &inTarget, ExprType inToType, bool asBool=false) = 0;
   virtual void convertResult(ExprType inSrcType, const JitVal &inTarget, ExprType inToType) = 0;
   virtual void convertReturnReg(ExprType inSrcType, const JitVal &inTarget, ExprType inToType, bool asBool=false) = 0;
   virtual void genVariantValueTemp0(int inOffset, const JitVal &inDest, ExprType destType) = 0;
   virtual void returnNull(const JitVal &inTarget, ExprType inToType) = 0;

   virtual void beginGeneration() = 0;
   virtual CppiaFunc finishGeneration() = 0;
   // Before the first pass: the code made is the function as a run entry for
   //  inPlan's typed calls from host code, an hx::ScriptClosureRunEntry that
   //  takes the closure and the arguments itself and writes the result where
   //  the call wants it, rather than the function's own code
   virtual void setRunEntry(const JitRunEntryPlan *inPlan) = 0;

   virtual void setFunctionDebug() = 0;
   virtual void setLineDebug() = 0;

   virtual LabelId setContinuePos(LabelId inNewPos) = 0;
   virtual void  addContinue() = 0;
   virtual void  swapBreakList(QuickVec<JumpId> &ioBreakList) = 0;
   virtual void  addBreak() = 0;
   virtual void  setBreakTarget() = 0;

   virtual ThrowList *pushCatching(ThrowList *inCatching) = 0;
   virtual void  popCatching(ThrowList *) = 0;
   virtual void  addThrow() = 0;
   virtual void  checkException() = 0;

   // Unconditional
   virtual JumpId jump(LabelId inTo=0) = 0;
   virtual void   jump(const JitVal &inWhere) = 0;
   // Conditional - int/pointer
   virtual JumpId compare(JitCompare condition, const JitVal &v0, const JitVal &v1, LabelId andJump=0) = 0;
   // Conditional - Float
   virtual JumpId fcompare(JitCompare condition, const JitVal &v0, const JitVal &v1, LabelId andJump, bool inReverse) = 0;
   // Conditional - String
   virtual JumpId scompare(JitCompare condition, const JitVal &v0, const JitVal &v1, LabelId andJump=0) = 0;
   // Link
   virtual void  comeFrom(JumpId inWhere) = 0;
   virtual LabelId  addLabel() = 0;

   inline  JumpId notNull(const JitVal &v0) { return compare(cmpP_NOT_ZERO, v0, (void *)0); }

   virtual void setMaxPointer() = 0;

   virtual int  getBaseSize() = 0;
   virtual void setLineOffset( int inOffset ) = 0;
   virtual int  getLineOffset( ) = 0;
   virtual void setOnReturn( OnReturnFunc inFunc, int inStackSize ) = 0;
   virtual void addReturn() = 0;

   virtual void trace(const char *inValue) = 0;
   virtual void traceObject(const char *inLabel, const JitVal &inValue) = 0;
   virtual void tracePointer(const char *inLabel, const JitVal &inValue) = 0;
   virtual void traceFloat(const char *inLabel, const JitVal &inValue) = 0;
   virtual void traceStrings(const char *inS0, const char *inS1) = 0;
   virtual void traceInt(const char *inLabel, const JitVal &inValue) = 0;
   virtual void traceString(const char *inLabel, const JitVal &inValue) = 0;

   virtual void negate(const JitVal &inDest, const JitVal &inSrc) = 0;
   virtual void add(const JitVal &inDest, const JitVal &v0, const JitVal &v1 ) = 0;
   virtual void bitOp(BitOp inOp, const JitVal &inDest, const JitVal &v0, const JitVal &v1 ) = 0;
   virtual void bitNot(const JitVal &inDest, const JitVal &v0 ) = 0;
   virtual void mult(const JitVal &inDest, const JitVal &v0, const JitVal &v1, bool asFloat ) = 0;
   virtual void sub(const JitVal &inDest, const JitVal &v0, const JitVal &v1, bool asFloat ) = 0;
   virtual void fdiv(const JitVal &inDest, const JitVal &v0, const JitVal &v1 ) = 0;
   virtual void divmod() = 0;
   virtual void move(const JitVal &inDest, const JitVal &src) = 0;
   //virtual void compare(Condition condition,const JitVal &v0, const JitVal &v1) = 0;


   //virtual void call(CppiaFunc func, JitType inReturnType=jtVoid)=0;
   //virtual void call(const JitVal &inFunc, JitType inReturnType=jtVoid)=0;
   virtual void call(const JitVal &inFunc, const JitVal &inArg0)=0;

   virtual void callNative(void *func)=0;
   virtual void callNative(void *func, const JitVal &inArg0)=0;
   virtual void callNative(void *func, const JitVal &inArg0, const JitVal &inArg1)=0;
   virtual void callNative(void *func, const JitVal &inArg0, const JitVal &inArg1, const JitVal &inArg2)=0;
   // Calls func with its arguments already in place, the integer and pointer ones
   //  in SLJIT_R0 on and the floating ones in SLJIT_FR0 on, of the sljit types
   //  inArgTypes names. The result is in sJitReturnReg, or sJitTempF0 for a Float
   virtual void callNativeArgs(void *func, int inArgTypes, int inIntArgs, int inFloatArgs)=0;


};


struct JitTemp : public JitVal
{
   CppiaCompiler *compiler;
   int size;

   JitTemp(CppiaCompiler *inCompiler, JitType inType)
      : JitVal(inType, inCompiler->allocTemp(inType), jposLocal, sLocalReg)
   {
      compiler = inCompiler;
      size =  getJitTypeSize( inType );
   }


   JitTemp(CppiaCompiler *inCompiler, ExprType inType)
      : JitVal(getJitType(inType), inCompiler->allocTemp( getJitType(inType)), jposLocal, sLocalReg)
   {
      compiler = inCompiler;
      size =  getJitTypeSize( getJitType(inType) );
   }


   JitTemp(CppiaCompiler *inCompiler, ExprType inType, int inSize)
      : JitVal(getJitType(inType), inCompiler->allocTempSize(inSize), jposLocal, sLocalReg)
   {
      compiler = inCompiler;
      size = inSize;
   }


   ~JitTemp()
   {
      compiler->freeTempSize(size);
   }

   JitVal star(JitType inType=jtPointer, size_t inOffset=0) { return JitVal(inType, offset+(int)inOffset, jposStar, sLocalReg, 0); }
   JitVal star(ExprType inType, size_t inOffset=0) { return JitVal(getJitType(inType), offset+(int)inOffset, jposStar, sLocalReg, 0); }

};

struct JitMultiArgs : public JitTemp
{
   // Float, so address is passed to native function
   JitMultiArgs(CppiaCompiler *inCompiler, int inN) : JitTemp(inCompiler, etFloat, inN*sizeof(JitMultiArg) )
   {
   }

   JitVal arg(int inIndex,JitType inType=jtPointer) { return (*this + inIndex*sizeof(JitMultiArg)).as(inType); }
   JitVal arg(int inIndex,ExprType inType) { return arg(inIndex,getJitType(inType)); }

};

struct JitSave
{
   JitTemp temp;
   JitVal  value;

   JitSave(CppiaCompiler *compiler, const JitVal &val)
      : temp(compiler, val.type), value(val)
   {
      compiler->move(temp, value);
   }
   ~JitSave()
   {
      temp.compiler->move(value,temp);
   }
};



struct AutoFramePos
{
   CppiaCompiler *compiler;
   int framePos;

   AutoFramePos(CppiaCompiler *inCompiler)
   {
      compiler = inCompiler;
      framePos=compiler->getCurrentFrameSize();
   }

   ~AutoFramePos()
   {
      compiler->restoreFrameSize(framePos);
   }
};


// objVal - should not be sJitTemp1
void genWriteBarrier(CppiaCompiler *compiler, JitReg objVal, JitVal valuePtr);

// The vtables of the Int and Float boxes and the offsets of their values, set
//  before main by Dynamic.cpp. Only those two classes have them
extern void *gIntBoxVTable;
extern void *gFloatBoxVTable;
extern int gIntBoxValueOffset;
extern int gFloatBoxValueOffset;


}

#endif
