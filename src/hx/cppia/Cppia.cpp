#include <hxcpp.h>
#include <hx/Scriptable.h>
#include <hx/GC.h>
#include <stdio.h>
#include <vector>
#include <string>

#include "Cppia.h"
#include "CppiaStream.h"
#include <stdlib.h>

void __hx_stack_set_last_exception();

#if defined(CPPIA_JIT) && defined(HXCPP_STACK_TRACE)
static void SLJIT_FUNC jitSetLastException()
{
   __hx_stack_set_last_exception();
}
#endif


// Really microsoft?
#ifdef interface
  #undef interface
#endif


namespace hx
{
//#define SJLJ_RETURN 1

bool gEnableJit = false;
// HXCPP_CPPIA_EAGER_JIT compiles all of a module's functions when it loads, as the JIT
// did before it compiled each one on its first call
#ifdef HXCPP_CPPIA_EAGER_JIT
bool gLazyJit = false;
#else
bool gLazyJit = true;
#endif

// Outside the collected heap, and no value a script throws can be it
hx::Object *const gThrownNull = new (hx::NewObjConst) hx::Object();


#ifdef DEBUG_RETURN_TYPE
int gLastRet = etVoid;
#endif

static bool isNumeric(ExprType t) { return t==etInt || t==etFloat; }

// The type of the value one of several expressions gives, as a conditional or a
//  switch does: their type where they all give an Int, a Float or a String, so an
//  operator on it takes its typed form, and else an Object, as an expression's
//  type is by default. An Int that is a Bool boxes as a Bool, so they must all be
//  Bools, or none
struct ValueTypeOf
{
   ExprType type;
   bool isBool;
   bool first;

   ValueTypeOf() : type(etObject), isBool(false), first(true) { }

   void add(CppiaExpr *inExpr)
   {
      ExprType t = inExpr->getType();
      bool b = t==etInt && inExpr->isBoolInt();
      if (t!=etInt && t!=etFloat && t!=etString)
         t = etObject;
      if (first)
      {
         type = t;
         isBool = b;
         first = false;
      }
      else if (t!=type || b!=isBool)
      {
         type = etObject;
         isBool = false;
      }
   }
};


void cppiaClassMark(CppiaClassInfo *inClass,hx::MarkContext *__inCtx);
void cppiaClassVisit(CppiaClassInfo *inClass,hx::VisitContext *__inCtx);
int getScriptId(hx::Class inClass);

#ifndef __has_builtin
#define __has_builtin(x) 0
#endif

void CppiaTrap( )
{
    // Good when using gdb, and to collect a core ...
    #if __has_builtin(__builtin_trap)
    __builtin_trap();
    #else
    (* (int *) 0) = 0;
    #endif
}



// --- StackLayout ---



// 'this' pointer is in slot 0 and captureSize(0) ...
StackLayout::StackLayout(StackLayout *inParent) :
   size( sizeof(void *) ), captureSize(sizeof(void *)), parent(inParent)
{
}


void StackLayout::dump(Array<String> &inStrings, std::string inIndent)
{
   CPPIALOG("%sCapture:\n",inIndent.c_str());
   for(int i=0;i<captureVars.size();i++)
      CPPIALOG("%s %s\n", inIndent.c_str(), inStrings[captureVars[i]->nameId].out_str() );
   if (parent)
      parent->dump(inStrings,inIndent + "   ");
}


CppiaStackVar *StackLayout::findVar(int inId)
{
   if (varMap[inId])
      return varMap[inId];
   CppiaStackVar *var = parent ? parent->findVar(inId) : 0;
   if (!var)
      return 0;

   // The closure copies it from the frame that makes it, so the jit keeps it there
   var->closureCaptured = true;
   CppiaStackVar *closureVar = new CppiaStackVar(var,size,captureSize);
   varMap[inId] = closureVar;
   captureVars.push_back(closureVar);
   return closureVar;
}

// --- CppiaCtx functions ----------------------------------------

#ifdef CPPIA_JIT
void CppiaExpr::genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType)
{
   compiler->trace(getName());
}

JumpId CppiaExpr::genCompare(CppiaCompiler *compiler,bool inReverse,LabelId inLabel)
{
   genCode(compiler,sJitTemp0.as(jtInt), etInt);
   // inReverse = false -> jump if not 0
   // inReverse = true  -> jump if zero
   return compiler->compare(inReverse ? cmpI_EQUAL : cmpI_NOT_EQUAL, sJitTemp0, (int)0, inLabel);
}


// Jitted operators on Dynamics read the number an Int or a Float box holds in line,
//  and leave anything else to the runtime's Dynamic operators, as before

static bool isIntOrObject(ExprType t) { return t==etInt || t==etObject; }

// How a jitted + or compare of Dynamics takes an operand: as the Int, or with
//  inFloats the Float, it has, which boxes as an Int or a Float box does, or else
//  as a Dynamic whose box it looks at. A Bool is a Dynamic: it boxes as a Bool
static ExprType dynamicOperandType(CppiaExpr *inExpr, bool inFloats)
{
   ExprType t = inExpr->getType();
   if (t==etInt && !inExpr->isBoolInt())
      return etInt;
   if (t==etFloat && inFloats)
      return etFloat;
   return etObject;
}

// Moves the Int an operand gives to inDest: its value when it is an Int, or the
//  value of the Int box a Dynamic holds. A Dynamic holding null jumps to one of
//  ioNull, and holding anything else to one of ioOther. A Dynamic goes through
//  sJitTemp0
static void genIntOperand(CppiaCompiler *compiler, const JitVal &inValue, ExprType inType,
                          const JitVal &inDest, std::vector<JumpId> &ioNull, std::vector<JumpId> &ioOther)
{
   if (inType==etInt)
   {
      compiler->move(inDest.as(jtInt), inValue.as(jtInt));
      return;
   }
   compiler->move(sJitTemp0.as(jtPointer), inValue.as(jtPointer));
   ioNull.push_back( compiler->compare(cmpP_ZERO, sJitTemp0.as(jtPointer), (void *)0) );
   ioOther.push_back( compiler->compare(cmpP_NOT_EQUAL, sJitTemp0.star(jtPointer), JitVal(gIntBoxVTable)) );
   compiler->move(inDest.as(jtInt), sJitTemp0.star(jtInt, gIntBoxValueOffset));
}

// Moves the Float an operand gives to inDest: its value as a Float when it is an
//  Int or a Float, or the value of the Int or Float box a Dynamic holds. A Dynamic
//  holding anything else, or null, jumps to one of ioOther. A Dynamic goes through
//  sJitTemp0 and sJitTemp1
static void genFloatOperand(CppiaCompiler *compiler, const JitVal &inValue, ExprType inType,
                            const JitVal &inDest, std::vector<JumpId> &ioOther)
{
   if (inType!=etObject)
   {
      compiler->convert(inValue, inType, inDest, etFloat);
      return;
   }
   compiler->move(sJitTemp0.as(jtPointer), inValue.as(jtPointer));
   ioOther.push_back( compiler->compare(cmpP_ZERO, sJitTemp0.as(jtPointer), (void *)0) );
   compiler->move(sJitTemp1.as(jtPointer), sJitTemp0.star(jtPointer));
   JumpId notInt = compiler->compare(cmpP_NOT_EQUAL, sJitTemp1.as(jtPointer), JitVal(gIntBoxVTable));
   compiler->convert(sJitTemp0.star(jtInt, gIntBoxValueOffset), etInt, inDest, etFloat);
   JumpId done = compiler->jump();
   compiler->comeFrom(notInt);
   ioOther.push_back( compiler->compare(cmpP_NOT_EQUAL, sJitTemp1.as(jtPointer), JitVal(gFloatBoxVTable)) );
   compiler->move(inDest.as(jtFloat), sJitTemp0.star(jtFloat, gFloatBoxValueOffset));
   compiler->comeFrom(done);
}

// The Dynamic an operand left at inValue as inType gives, which is the value
//  itself for a Dynamic, or the Int or Float boxed into inTemp
static JitVal genBoxedOperand(CppiaCompiler *compiler, const JitVal &inValue, ExprType inType, const JitVal &inTemp)
{
   if (inType==etObject)
      return inValue;
   compiler->convert(inValue, inType, inTemp, etObject);
   return inTemp;
}

static void jumpsHere(CppiaCompiler *compiler, std::vector<JumpId> &inJumps)
{
   for(int i=0;i<inJumps.size();i++)
      compiler->comeFrom(inJumps[i]);
   inJumps.clear();
}

#endif




// --- CppiaDynamicExpr ----------------------------------------
// Delegates to 'runObject'



int  CppiaDynamicExpr::runInt(CppiaCtx *ctx)
{
   hx::Object *obj = runObject(ctx);
   return ValToInt(obj);
}
Float CppiaDynamicExpr::runFloat(CppiaCtx *ctx)
{
   return ValToFloat(runObject(ctx));
}
::String CppiaDynamicExpr::runString(CppiaCtx *ctx)
{
  hx::Object *result = runObject(ctx);
  BCR_CHECK;
  return result ? result->toString() : String();
}

void  CppiaDynamicExpr::runVoid(CppiaCtx *ctx)
{
   runObject(ctx);
}


// --- CppiaVoidExpr ----------------------------------------
// Delegates to 'runInt'
struct CppiaVoidExpr : public CppiaExpr
{
   CppiaVoidExpr(const CppiaExpr *inSrc=0) : CppiaExpr(inSrc) {}

   const char *getName() HXCPP_OVERRIDE { return "CppiaVoidExpr"; }

   ExprType getType() HXCPP_OVERRIDE { return etVoid; }

   int  runInt(CppiaCtx *ctx) HXCPP_OVERRIDE { runVoid(ctx); return 0; }
   Float       runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE { runVoid(ctx); return 0.0; }
   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE { runVoid(ctx); return String(); }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { runVoid(ctx); return 0; }
   void        runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE = 0;
};




// --- CppiaIntExpr ----------------------------------------
// Delegates to 'runInt'

struct CppiaIntExpr : public CppiaExpr
{
   CppiaIntExpr(const CppiaExpr *inSrc=0) : CppiaExpr(inSrc) {}

   const char *getName() HXCPP_OVERRIDE { return "CppiaIntExpr"; }
   ExprType getType() HXCPP_OVERRIDE { return etInt; }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE { runInt(ctx); }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE { return runInt(ctx); }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { return Dynamic(runInt(ctx)).mPtr; }
   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE { return String(runInt(ctx)); }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE = 0;
};


// --- CppiaBoolExpr ----------------------------------------
// Delegates to 'runInt'

struct CppiaBoolExpr : public CppiaIntExpr
{
   CppiaBoolExpr(const CppiaExpr *inSrc=0) : CppiaIntExpr(inSrc) {}

   const char *getName() HXCPP_OVERRIDE { return "CppiaBoolExpr"; }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { return Dynamic(runInt(ctx) ? true : false).mPtr; }
   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE { return runInt(ctx)?HX_CSTRING("true") : HX_CSTRING("false");}
   bool isBoolInt() HXCPP_OVERRIDE { return true; }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JumpId notCondition = genCompare(compiler, true, 0);

      if (destType==etString || destType==etFloat)
      {
         // "true" or "false", or 1 or 0 as a Float, from an Int
         compiler->move(sJitReturnReg.as(jtInt), (int)1);
         JumpId done = compiler->jump();
         compiler->comeFrom(notCondition);
         compiler->move(sJitReturnReg.as(jtInt), (int)0);
         compiler->comeFrom(done);
         compiler->convertReturnReg(etInt, inDest, destType, true);
         return;
      }

      if (destType==etObject)
         compiler->move(inDest, (void *)Dynamic(true).mPtr);
      else
         compiler->move(inDest, (int)1);

      JumpId notDone = compiler->jump();
      compiler->comeFrom(notCondition);
      if (destType==etObject)
         compiler->move(inDest, (void *)Dynamic(false).mPtr);
      else
         compiler->move(inDest, (int)0);

      compiler->comeFrom(notDone);
   }
   #endif
};


// ------------------------------------------------------




static void ReadExpressions(Expressions &outExpressions, CppiaStream &stream,int inN=-1)
{
   // Every expression takes at least a byte, so a count past the data left is
   // malformed, and would otherwise size the list before failing to fill it
   int count = stream.checkCount(inN>=0 ? inN : stream.getInt());
   outExpressions.resize(count);

   for(int i=0;i<count;i++)
      outExpressions[i] =  createCppiaExpr(stream);
}



void LinkExpressions(Expressions &ioExpressions, CppiaModule &data)
{
   for(int i=0;i<ioExpressions.size();i++)
      ioExpressions[i] = ioExpressions[i]->link(data);
}


CppiaExpr *convertToFunction(CppiaExpr *inExpr);






bool TypeData::isClassOf(Dynamic inInstance)
{
   if (cppiaClass)
      return cppiaClass->getClass()->VCanCast(inInstance.mPtr);
   else if (haxeClass.mPtr)
      return __instanceof(inInstance,haxeClass) || isDynamic;

   return false;
}


// Whether a safe cast lets the object through. A null fits all but an interface, as in compiled code
bool TypeData::canCast(hx::Object *inObject)
{
   return inObject ? isClassOf(inObject) : !isInterface;
}



CppiaExpr *convertToFunction(CppiaExpr *inExpr) { return new ScriptCallable(inExpr); }


template<typename T>
static hx::Object *convert(hx::Object *obj)
{
   Array_obj<T> *alreadyGood = dynamic_cast<Array_obj<T> *>(obj);
   if (alreadyGood)
      return alreadyGood;
   cpp::VirtualArray_obj *varray = dynamic_cast<cpp::VirtualArray_obj *>(obj);
   if (varray)
   {
      return Array<T>( cpp::VirtualArray(varray) ).mPtr;
   }
   int n = obj->__length();
   Array<T> result = Array_obj<T>::__new(n,n);
   for(int i=0;i<n;i++)
      result->__unsafe_set(i, obj->__GetItem(i));
   return result.mPtr;
}


hx::Object *DynamicToArrayType(hx::Object *obj, ArrayType arrayType)
{
   switch(arrayType)
   {
      case arrBool:         return convert<bool>(obj);
      case arrUnsignedChar: return convert<unsigned char>(obj);
      case arrInt:          return convert<int>(obj);
      case arrFloat:        return convert<Float>(obj);
      case arrFloat32:      return convert<float>(obj);
      case arrString:       return convert<String>(obj);
      case arrAny:
      {
         ArrayBase *base = dynamic_cast<ArrayBase *>(obj);
         if (base)
            return new cpp::VirtualArray_obj(base);
         return dynamic_cast<cpp::VirtualArray_obj *>(obj);
      }
      case arrObject:       return convert<Dynamic>(obj);
      case arrNotArray:     throw "Bad cast";
   }

   return 0;
}





void runFunExpr(CppiaCtx *ctx, ScriptCallable *inFunExpr, hx::Object *inThis, Expressions &inArgs )
{
   unsigned char *pointer = ctx->pointer;
   inFunExpr->pushArgs(ctx, inThis, inArgs);
   BCR_VCHECK;
   AutoStack save(ctx,pointer);
   ctx->runVoid( inFunExpr );
}


hx::Object *runFunExprDynamic(CppiaCtx *ctx, ScriptCallable *inFunExpr, hx::Object *inThis, Array<Dynamic> &inArgs )
{
   unsigned char *pointer = ctx->pointer;
   inFunExpr->pushArgsDynamic(ctx, inThis, inArgs);
   AutoStack save(ctx,pointer);
   if (inFunExpr->isBoolReturn)
      return Dynamic(ctx->runInt(inFunExpr) ? true : false ).mPtr;
   return runContextConvertObject(ctx, inFunExpr->getReturnType(), inFunExpr );
}


void runFunExprDynamicVoid(CppiaCtx *ctx, ScriptCallable *inFunExpr, hx::Object *inThis, Array<Dynamic> &inArgs )
{
   unsigned char *pointer = ctx->pointer;
   inFunExpr->pushArgsDynamic(ctx, inThis, inArgs);
   AutoStack save(ctx,pointer);
   ctx->runVoid(inFunExpr);
}



struct BlockCallable : public ScriptCallable
{
   BlockCallable(CppiaExpr *inExpr) : ScriptCallable(inExpr)
   {
   }

   ExprType getType() HXCPP_OVERRIDE { return body->getType(); }
   bool isBoolInt() HXCPP_OVERRIDE { return body->isBoolInt(); }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      unsigned char *pointer = ctx->pointer;
      ctx->push( ctx->getThis(false) );
      AutoStack save(ctx,pointer);
      addStackVarsSpace(ctx);
      CPPIA_STACK_FRAME(this);
      CPPIA_STACK_LINE(this);
      body->runVoid(ctx);
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      unsigned char *pointer = ctx->pointer;
      ctx->push( ctx->getThis(false) );
      AutoStack save(ctx,pointer);
      addStackVarsSpace(ctx);
      CPPIA_STACK_FRAME(this);
      CPPIA_STACK_LINE(this);
      return body->runInt(ctx);
   }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      unsigned char *pointer = ctx->pointer;
      ctx->push( ctx->getThis(false) );
      AutoStack save(ctx,pointer);
      addStackVarsSpace(ctx);
      CPPIA_STACK_FRAME(this);
      CPPIA_STACK_LINE(this);
      return body->runFloat(ctx);
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      unsigned char *pointer = ctx->pointer;
      ctx->push( ctx->getThis(false) );
      AutoStack save(ctx,pointer);
      addStackVarsSpace(ctx);
      CPPIA_STACK_FRAME(this);
      CPPIA_STACK_LINE(this);
      return body->runObject(ctx);
   }
};


struct BlockExpr : public CppiaExpr
{
   Expressions expressions;

   BlockExpr(CppiaStream &stream)
   {
      ReadExpressions(expressions,stream);
   }

   CppiaExpr *link(CppiaModule &data) HXCPP_OVERRIDE
   {
      if (data.layout==0)
      {
         CppiaExpr *blockFunc = new BlockCallable(this);
         return blockFunc->link(data);
      }

      LinkExpressions(expressions,data);
      return this;
   }

   const char *getName() HXCPP_OVERRIDE { return "BlockExpr"; }
   int firstLine() HXCPP_OVERRIDE { return expressions.size() ? expressions[0]->firstLine() : line; }
   ExprType getType() HXCPP_OVERRIDE
   {
      if (expressions.size()==0)
         return etNull;
      return expressions[expressions.size()-1]->getType();
   }
   // With the type of its last expression goes whether that Int is a Bool
   bool isBoolInt() HXCPP_OVERRIDE
   {
      return expressions.size()>0 && expressions[expressions.size()-1]->isBoolInt();
   }

   #define BlockExprRun(ret,name,defVal) \
     ret name(CppiaCtx *ctx) HXCPP_OVERRIDE \
     { \
        int last = expressions.size()-1; \
        for(int a=0;a<last;a++) \
        { \
          CPPIA_STACK_LINE(expressions[a]); \
          expressions[a]->runVoid(ctx); \
          BCR_CHECK; \
        } \
        if (last>=0) \
           return expressions[last]->name(ctx); \
        return defVal; \
     }
   BlockExprRun(int,runInt,0)
   BlockExprRun(Float ,runFloat,0)
   BlockExprRun(String,runString,null())
   BlockExprRun(hx::Object *,runObject,0)
   void  runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (expressions.size()==0)
         return;
      CppiaExpr **e = &expressions[0];
      CppiaExpr **end = e+expressions.size();
      for(;e<end && !ctx->breakContReturn && !ctx->exception;e++)
      {
         CPPIA_STACK_LINE((*e));
         (*e)->runVoid(ctx);
      }
   }


   #ifdef CPPIA_JIT
   #ifdef HXCPP_DEBUGGER
   static void SLJIT_FUNC onLineChanged(CppiaCtx *ctx)
   {
      __hxcpp_on_line_changed(ctx);
   }

   // As CPPIA_STACK_LINE does in the interpreter: while the debugger has
   // breakpoints set or is stepping, each line calls the debugger's line hook
   static void genLineHook(CppiaCompiler *compiler)
   {
      // A lock-free std::atomic<bool> is a plain byte
      static_assert(sizeof(hx::gShouldCallHandleBreakpoints)==1, "the jit reads the flag as a byte");
      compiler->move( sJitTemp0, JitVal((void *)&hx::gShouldCallHandleBreakpoints) );
      compiler->move( sJitTemp0, sJitTemp0.star(jtByte,0) );
      JumpId noHook = compiler->compare( cmpI_EQUAL, sJitTemp0.as(jtInt), (int)0 );
      compiler->callNative( (void *)onLineChanged, sJitCtx );
      compiler->comeFrom(noHook);
   }
   #endif

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      int n = expressions.size();
      int lineOffset = compiler->getLineOffset();
      //compiler->trace(filename);
      for(int i=0;i<n;i++)
      {
         if (lineOffset)
         {
            compiler->move( JitLocalPos(lineOffset, jtInt), expressions[i]->line );
            #ifdef HXCPP_DEBUGGER
            genLineHook(compiler);
            #endif
         }
         //compiler->traceInt("line",expressions[i]->line);
         if (i<n-1)
            expressions[i]->genCode(compiler);
         else
            expressions[i]->genCode(compiler, inDest, destType);
      }
   }
   #endif

};

struct IfElseExpr : public CppiaExpr
{
   CppiaExpr *condition;
   CppiaExpr *doIf;
   CppiaExpr *doElse;
   ValueTypeOf valueType;

   const char *getName() HXCPP_OVERRIDE { return "IfElseExpr"; }
   IfElseExpr(CppiaStream &stream)
   {
      condition = createCppiaExpr(stream);
      doIf = createCppiaExpr(stream);
      doElse = createCppiaExpr(stream);
   }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      condition = condition->link(inModule);
      doIf = doIf->link(inModule);
      doElse = doElse->link(inModule);
      valueType.add(doIf);
      valueType.add(doElse);
      return this;
   }

   // Without it, c ? a : b used as a Float made a compare or an addition on it
   //  take its Dynamic form, which boxes the value each time
   ExprType getType() HXCPP_OVERRIDE { return valueType.type; }
   bool isBoolInt() HXCPP_OVERRIDE { return valueType.isBool; }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (condition->runInt(ctx))
         doIf->runVoid(ctx);
      else
         doElse->runVoid(ctx);
   }
   #define IF_ELSE_RUN(TYPE,NAME) \
   TYPE NAME(CppiaCtx *ctx) HXCPP_OVERRIDE \
   { \
      if (condition->runInt(ctx)) \
      { \
         BCR_CHECK; \
         return doIf->NAME(ctx); \
      } \
      BCR_CHECK; \
      return doElse->NAME(ctx); \
   }
   IF_ELSE_RUN(hx::Object *,runObject)
   IF_ELSE_RUN(int,runInt)
   IF_ELSE_RUN(String,runString)
   IF_ELSE_RUN(Float,runFloat)

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JumpId ifNot = condition->genCompare(compiler,true);
      doIf->genCode(compiler,inDest,destType);
      JumpId doneIf = compiler->jump();

      compiler->comeFrom(ifNot);
      doElse->genCode(compiler,inDest,destType);

      compiler->comeFrom(doneIf);
   }
   #endif
};


struct IfExpr : public CppiaDynamicExpr
{
   CppiaExpr *condition;
   CppiaExpr *doIf;

   IfExpr(CppiaStream &stream)
   {
      condition = createCppiaExpr(stream);
      doIf = createCppiaExpr(stream);
   }

   const char *getName() HXCPP_OVERRIDE { return "IfExpr"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      condition = condition->link(inModule);
      doIf = doIf->link(inModule);
      return this;
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { runVoid(ctx); return 0; }
   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (condition->runInt(ctx))
      {
         BCR_VCHECK;
         doIf->runVoid(ctx);
      }
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JumpId ifNot = condition->genCompare(compiler,true);
      doIf->genCode(compiler,inDest,destType);
      compiler->comeFrom(ifNot);
   }
   #endif
};


struct CppiaIsNull : public CppiaBoolExpr
{
   CppiaExpr *condition;

   CppiaIsNull(CppiaStream &stream) { condition = createCppiaExpr(stream); }

   const char *getName() HXCPP_OVERRIDE { return "IsNull"; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      condition = condition->link(inModule);
      return this;
   }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (condition->getType()==etString)
         return condition->runString(ctx)==null();
      else
         return condition->runObject(ctx)==0;
   }

   #ifdef CPPIA_JIT
   JumpId genCompare(CppiaCompiler *compiler,bool inReverse,LabelId inLabel) HXCPP_OVERRIDE
   {
      if (condition->getType()==etString)
      {
         JitTemp val(compiler,jtString);
         condition->genCode(compiler, val, etString);
         return compiler->compare(inReverse ? cmpP_NOT_EQUAL : cmpP_EQUAL, val.as(jtPointer) + StringOffset::Ptr, (void *)0, inLabel);
      }
      else
      {
         condition->genCode(compiler, sJitTemp0, etObject);
         // inReverse = false -> jump if not 0
         // inReverse = true  -> jump if zero
         return compiler->compare(inReverse ? cmpP_NOT_EQUAL : cmpP_EQUAL, sJitTemp0.as(jtPointer), (void *)0, inLabel);
      }
   }
   #endif

};


struct CppiaIsNotNull : public CppiaBoolExpr
{
   CppiaExpr *condition;

   CppiaIsNotNull(CppiaStream &stream) { condition = createCppiaExpr(stream); }

   const char *getName() HXCPP_OVERRIDE { return "IsNotNull"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE { condition = condition->link(inModule); return this; }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (condition->getType()==etString)
         return condition->runString(ctx)!=null();
      else
         return condition->runObject(ctx)!=0;
   }


   #ifdef CPPIA_JIT
   JumpId genCompare(CppiaCompiler *compiler,bool inReverse,LabelId inLabel) HXCPP_OVERRIDE
   {
      if (condition->getType()==etString)
      {
         JitTemp val(compiler,jtString);
         condition->genCode(compiler, val, etString);
         return compiler->compare(inReverse ? cmpP_EQUAL : cmpP_NOT_EQUAL, val.as(jtPointer) + StringOffset::Ptr, (void *)0, inLabel);
      }
      else
      {
         condition->genCode(compiler, sJitTemp0, etObject);
      // inReverse = false -> jump if not 0
      // inReverse = true  -> jump if zero
         return compiler->compare(inReverse ? cmpP_EQUAL : cmpP_NOT_EQUAL, sJitTemp0.as(jtPointer), (void *)0, inLabel);
      }
   }
   #endif

};


#ifdef CPPIA_JIT
void genFunctionResult(CppiaCompiler *compiler,const JitVal &inDest, ExprType destType, ExprType returnType, bool isBoolReturn)
{
      compiler->checkException();

      // result is at 'framePos'
      if (isBoolReturn && (destType==etObject || destType==etString))
      {
         JumpId isZero = compiler->compare(cmpI_EQUAL,JitFramePos(compiler->getCurrentFrameSize()).as(jtInt),(int)0);
         if (destType==etObject)
            compiler->move(inDest.as(jtPointer),(void *)Dynamic(true).mPtr);
         else
         {
            compiler->move(inDest.as(jtInt),String(true).length);
            compiler->move(inDest.as(jtPointer)+StringOffset::Ptr,(void *)String(true).raw_ptr());
         }
         JumpId done = compiler->jump();

         compiler->comeFrom(isZero);

         if (destType==etObject)
            compiler->move(inDest.as(jtPointer),(void *)Dynamic(false).mPtr);
         else
         {
            compiler->move(inDest.as(jtInt),String(false).length);
            compiler->move(inDest.as(jtPointer)+StringOffset::Ptr,(void *)String(false).raw_ptr());
         }

         compiler->comeFrom(done);
      }
      else
      {
         compiler->convertResult( returnType, inDest, destType );
      }
}

// Compiles a function the JIT left to its first call, then calls it as compiled
// code calls one, with its frame in place
static void SLJIT_FUNC callLazy(CppiaCtx *ctx, ScriptCallable *function)
{
   TRY_NATIVE
   function->compileLazy();
   CATCH_NATIVE
   if (!ctx->exception)
      function->getCompiled()(ctx);
}

// Calls the compiled code in inCode, or when that is null, compiles the function in
// inFunction first
void genLazyCall(CppiaCompiler *compiler, const JitVal &inCode, const JitVal &inFunction)
{
   JumpId notCompiled = compiler->compare(cmpP_EQUAL, inCode.as(jtPointer), (void *)0);
   compiler->call( inCode, sJitCtx );
   JumpId done = compiler->jump();
   compiler->comeFrom(notCompiled);
   compiler->callNative( (void *)callLazy, sJitCtx, inFunction );
   compiler->comeFrom(done);
}

void genFunctionCall(ScriptCallable *function, CppiaCompiler *compiler,
                     const JitVal &inDest, ExprType destType, bool isBoolReturn, ExprType returnType,
                     CppiaExpr *thisExpr,  Expressions &args, const JitVal &inThisVal )
{
      int framePos = compiler->getCurrentFrameSize();

      // Push args...
      function->genArgs(compiler,thisExpr,args, inThisVal);

      compiler->restoreFrameSize(framePos);

      // Store new frame in context ...
      compiler->add( sJitCtxFrame, sJitFrame, JitVal(framePos) );

      // Compiled yet
      if (CppiaFunc code = function->getCompiled())
      {
         compiler->call( JitVal( (void *)code), sJitCtx );
      }
      else if (function->lazy)
      {
         // Compiled on its first call, which may be this one
         compiler->move( sJitTemp1, JitVal((void *)&function->compiled) );
         compiler->move( sJitTemp1, sJitTemp1.star() );
         genLazyCall(compiler, sJitTemp1, JitVal((void *)function));
      }
      else
      {
         // Compiled later
         compiler->move( sJitTemp1, JitVal((void *)&function->compiled) );
         compiler->call( sJitTemp1.star(), sJitCtx );
      }
      compiler->setMaxPointer();

      genFunctionResult(compiler, inDest, destType, returnType, isBoolReturn);

}
#endif




struct CallFunExpr : public CppiaExpr
{
   Expressions args;
   CppiaExpr   *thisExpr;
   ScriptCallable     *function;
   ExprType    returnType;
   bool        isBoolReturn;
   bool        isThisCall;

   CallFunExpr(const CppiaExpr *inSrc, CppiaExpr *inThisExpr, ScriptCallable *inFunction, Expressions &ioArgs, bool inThisCall )
      : CppiaExpr(inSrc)
   {
      args.swap(ioArgs);
      function = inFunction;
      thisExpr = inThisExpr;
      returnType = etVoid;
      isBoolReturn = false;
      isThisCall = inThisCall;
   }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      LinkExpressions(args,inModule);
      // Should already be linked
      //function = (ScriptCallable *)function->link(inModule);
      if (thisExpr)
         thisExpr = thisExpr->link(inModule);
      returnType = inModule.types[ function->returnTypeId ]->expressionType;
      isBoolReturn = inModule.types[ function->returnTypeId ]->haxeClass==ClassOf<bool>();
      return this;
   }

   const char *getName() HXCPP_OVERRIDE { return "CallFunExpr"; }
   ExprType getType() HXCPP_OVERRIDE { return returnType; }
   bool isBoolInt() HXCPP_OVERRIDE { return isBoolReturn; }

   #define CallFunExprVal(ret,name,funcName) \
   ret name(CppiaCtx *ctx) HXCPP_OVERRIDE \
   { \
      unsigned char *pointer = ctx->pointer; \
      function->pushArgs(ctx,thisExpr?thisExpr->runObject(ctx):ctx->getThis(false),args); \
      BCR_CHECK; \
      AutoStack save(ctx,pointer); \
      return funcName(ctx, function->getReturnType(), function); \
   }
   CallFunExprVal(int,runInt, runContextConvertInt);
   CallFunExprVal(Float ,runFloat, runContextConvertFloat);
   //CallFunExprVal(hx::Object * ,runObject, runContextConvertObject);
   //CallFunExprVal(String ,runString, runContextConvertString);

   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      unsigned char *pointer = ctx->pointer;
      function->pushArgs(ctx,thisExpr?thisExpr->runObject(ctx):ctx->getThis(false),args);
      BCR_CHECK;
      AutoStack save(ctx,pointer);
      if (isBoolReturn)
         return String(ctx->runInt(function) ? true : false );
      return runContextConvertString(ctx, function->getReturnType(), function);
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      unsigned char *pointer = ctx->pointer;
      function->pushArgs(ctx,thisExpr?thisExpr->runObject(ctx):ctx->getThis(false),args);
      BCR_CHECK;
      AutoStack save(ctx,pointer);
      if (isBoolReturn)
         return Dynamic(ctx->runInt(function) ? true : false ).mPtr;
      return runContextConvertObject(ctx, function->getReturnType(), function);
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      unsigned char *pointer = ctx->pointer;
      function->pushArgs(ctx,thisExpr?thisExpr->runObject(ctx):ctx->getThis(false),args);
      BCR_VCHECK;

      AutoStack save(ctx,pointer);
      ctx->runVoid(function);
   }

   #ifdef CPPIA_JIT
   static void SLJIT_FUNC callScriptable(CppiaCtx *inCtx, ScriptCallable *inScriptable)
   {
      CPPIALOG("callScriptable %p(%p) -> %p\n", inCtx, CppiaCtx::getCurrent(), inScriptable );
      CPPIALOG(" name = %s\n", inScriptable->getName());
      inScriptable->runFunction(inCtx);
      CPPIALOG(" Done scipt callable\n");
   }


   // Function Call
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      genFunctionCall(function, compiler, inDest, destType, isBoolReturn, returnType,thisExpr, args,
                      isThisCall ? (JitVal)sJitThis : JitVal());
   }


   #endif

};

// ---


struct CppiaExprWithValue : public CppiaDynamicExpr
{
   Dynamic     value;

   CppiaExprWithValue(const CppiaExpr *inSrc=0) : CppiaDynamicExpr(inSrc)
   {
      value.mPtr = 0;
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { return value.mPtr; }
   void mark(hx::MarkContext *__inCtx) HXCPP_OVERRIDE { HX_MARK_MEMBER(value); }
#ifdef HXCPP_VISIT_ALLOCS
   void visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE { HX_VISIT_MEMBER(value); }
#endif

   const char *getName() HXCPP_OVERRIDE { return "CppiaExprWithValue"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      inModule.markable.push_back(this);
      return this;
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE { runObject(ctx); }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (destType!=etNull && destType!=etVoid)
         compiler->convert( (void *)value.mPtr, etObject,  inDest, destType);
   }
   #endif

};

// ---


#ifdef CPPIA_JIT
void SLJIT_FUNC callDynamic(CppiaCtx *ctx, hx::Object *inFunction, int inArgs)
{
   if (!inFunction)
   {
      ctx->exception = Dynamic(HX_CSTRING("Null Function")).mPtr;
      __hx_stack_set_last_exception();
      return;
   }
   // ctx.frame points to 0th arg. The arguments are frame slots, which can
   //  be unaligned, so they are copied out and the result copied back
   unsigned char *base = ctx->frame;
   unsigned char *oldPointer = ctx->pointer;
   ctx->pointer = ctx->frame;

   #define CALL_DYNAMIC_ARG(n) CppiaCtx::getSlot<hx::Object *>(base + (n)*sizeof(hx::Object *))

   TRY_NATIVE
      hx::Object *result = 0;
#if (HXCPP_API_LEVEL>=500)
       Array<Dynamic> argArray = Array_obj<Dynamic>::__new(inArgs, inArgs);
       for (int s = 0; s < inArgs; s++)
           argArray[s] = CALL_DYNAMIC_ARG(s);
       result = inFunction->__Run(argArray).mPtr;
#else
      switch(inArgs)
      {
         case 0:
            result = inFunction->__run().mPtr;
            break;
         case 1:
            result = inFunction->__run(CALL_DYNAMIC_ARG(0)).mPtr;
            break;
         case 2:
            result = inFunction->__run(CALL_DYNAMIC_ARG(0),CALL_DYNAMIC_ARG(1)).mPtr;
            break;
         case 3:
            result = inFunction->__run(CALL_DYNAMIC_ARG(0),CALL_DYNAMIC_ARG(1),CALL_DYNAMIC_ARG(2)).mPtr;
            break;
         case 4:
            result = inFunction->__run(CALL_DYNAMIC_ARG(0),CALL_DYNAMIC_ARG(1),CALL_DYNAMIC_ARG(2),CALL_DYNAMIC_ARG(3)).mPtr;
            break;
         case 5:
            result = inFunction->__run(CALL_DYNAMIC_ARG(0),CALL_DYNAMIC_ARG(1),CALL_DYNAMIC_ARG(2),CALL_DYNAMIC_ARG(3),CALL_DYNAMIC_ARG(4)).mPtr;
            break;
         default:
            {
            Array<Dynamic> argArray = Array_obj<Dynamic>::__new(inArgs,inArgs);
            for(int s=0;s<inArgs;s++)
               argArray[s] = CALL_DYNAMIC_ARG(s);
            result = inFunction->__Run(argArray).mPtr;
            }
      }
#endif
      CppiaCtx::setSlot(base, result);
   CATCH_NATIVE
   #undef CALL_DYNAMIC_ARG
   ctx->pointer = oldPointer;
}
#endif




static int idx = 0;

struct CallDynamicFunction : public CppiaExprWithValue
{
   Expressions args;

   CallDynamicFunction(CppiaModule &inModule, const CppiaExpr *inSrc,
                       Dynamic inFunction, Expressions &ioArgs )
      : CppiaExprWithValue(inSrc)
   {
      args.swap(ioArgs);
      value = inFunction;
      inModule.markable.push_back(this);
   }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      LinkExpressions(args,inModule);
      return CppiaExprWithValue::link(inModule);
   }

   const char *getName() HXCPP_OVERRIDE { return "CallDynamicFunction"; }
   ExprType getType() HXCPP_OVERRIDE { return etObject; }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int n = args.size();
#if (HXCPP_API_LEVEL>=500)
      Array<Dynamic> argVals = Array_obj<Dynamic>::__new(n, n);
      for (int a = 0; a < n; a++)
      {
          argVals->__unsafe_set(a, Dynamic(args[a]->runObject(ctx)));
          BCR_CHECK;
      }
      return value->__Run(argVals).mPtr;
#else
      switch(n)
      {
         case 0:
            return value->__run().mPtr;
         case 1:
            {
               Dynamic arg0( args[0]->runObject(ctx) );
               BCR_CHECK;
               return value->__run(arg0).mPtr;
            }
         case 2:
            {
               Dynamic arg0( args[0]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg1( args[1]->runObject(ctx) );
               BCR_CHECK;
               return value->__run(arg0,arg1).mPtr;
            }
         case 3:
            {
               Dynamic arg0( args[0]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg1( args[1]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg2( args[2]->runObject(ctx) );
               BCR_CHECK;
               return value->__run(arg0,arg1,arg2).mPtr;
            }
         case 4:
            {
               Dynamic arg0( args[0]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg1( args[1]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg2( args[2]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg3( args[3]->runObject(ctx) );
               BCR_CHECK;
               return value->__run(arg0,arg1,arg2,arg3).mPtr;
            }
         case 5:
            {
               Dynamic arg0( args[0]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg1( args[1]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg2( args[2]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg3( args[3]->runObject(ctx) );
               BCR_CHECK;
               Dynamic arg4( args[4]->runObject(ctx) );
               BCR_CHECK;
               return value->__run(arg0,arg1,arg2,arg3,arg4).mPtr;
            }
      }

      Array<Dynamic> argVals = Array_obj<Dynamic>::__new(n,n);
      for(int a=0;a<n;a++)
      {
         argVals->__unsafe_set(a, Dynamic( args[a]->runObject(ctx) ));
         BCR_CHECK;
      }
      return value->__Run(argVals).mPtr;
#endif
   }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *result = runObject(ctx);
      return result ? result->__ToInt() : 0;
   }
   Float  runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *result = runObject(ctx);
      return result ? result->__ToDouble() : 0;
   }
   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *result = runObject(ctx);
      BCR_CHECK;
      return result ? result->toString() : String();
   }


   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      {
      AutoFramePos frame(compiler);

      for(int a=0;a<args.size();a++)
      {
         args[a]->genCode(compiler, JitFramePos(compiler->getCurrentFrameSize(),etObject), etObject);
         compiler->addFrame(etObject);
      }
      }

      compiler->add(sJitCtxFrame, sJitFrame, compiler->getCurrentFrameSize());

      compiler->callNative((void *)callDynamic,sJitCtx, (void *)value.mPtr,(int)args.size());

      compiler->checkException();
      if (destType!=etVoid && destType!=etNull)
         compiler->convertResult( etObject, inDest, destType );

      /*
      if (compiler.exceptionHandler)
      {
         sljit_jump *notZero = compiler.ifNotZero( CtxMemberVal(offsetof(CppiaCtx,exception)) );
         compiler.exceptionHandler->push_back(notZero);
      }
      else
      {
         sljit_jump *isZero = compiler.ifZero( CtxMemberVal(offsetof(CppiaCtx,exception)) );
         compiler.ret( );
         compiler.comeFrom(isZero);
      }

      // Result is at pointer
      if (inDest!=pointer)
         compiler.move( inDest, pointer );
      */
   }
   #endif

};

// The local inExpr reads, when it is a VarRef, or null. Defined after VarRef
CppiaStackVar *readLocal(CppiaExpr *inExpr, CppiaModule &inModule);

struct SetExpr : public CppiaExpr
{
   CppiaExpr *lvalue;
   CppiaExpr *value;
   AssignOp op;

   SetExpr(CppiaStream &stream,AssignOp inOp)
   {
      op = inOp;
      lvalue = createCppiaExpr(stream);
      value = createCppiaExpr(stream);
   }

   const char *getName() HXCPP_OVERRIDE { return "SetExpr"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (CppiaStackVar *local = readLocal(lvalue, inModule))
         local->writes++;
      lvalue = lvalue->link(inModule);
      value = value->link(inModule);
      if (op==aoSet)
         value = toArrayOf(value, lvalue->getArrayType());
      CppiaExpr *result = lvalue->makeSetter(op,value);
      if (!result)
      {
         CPPIALOG("Could not makeSetter.\n");
         inModule.where(lvalue);
         throw "Bad Set expr";
      }
      delete this;
      return result;
   }

};

enum CastOp
{
   castNOP,
   castDynamic,
   castInstance,
   castDataArray,
   castDynArray,
   castInt,
   castBool,
   castFloat,
   castString,
};


struct CastExpr : public CppiaDynamicExpr
{
   CppiaExpr *value;
   CastOp  op;
   int     typeId;
   ArrayType arrayType;
   TypeData *typeData;
   // A safe cast to Int, Float, Bool or String, which checks the type
   bool checked;
   // What null becomes there: 0, 0.0 or false, as on the static targets
   hx::Object *nullValue;

   CastExpr(CppiaStream &stream,CastOp inOp)
   {
      op = inOp;
      typeId = 0;
      typeData = 0;
      checked = false;
      nullValue = 0;
      if (op==castDataArray || op==castInstance)
         typeId = stream.getTypeId();

      value = createCppiaExpr(stream);
   }
   ExprType getType() HXCPP_OVERRIDE {
      return op==castInt || op==castBool ? etInt :
             op==castFloat ? etFloat :
             op==castString ? etString :
             etObject;
   }

   ArrayType getArrayType() HXCPP_OVERRIDE
   {
      return op==castDataArray || op==castDynArray ? arrayType : arrNotArray;
   }

   bool isBoolInt() HXCPP_OVERRIDE { return op == castBool; }

   hx::Object *checkedObject(CppiaCtx *ctx)
   {
      hx::Object *obj = value->runObject(ctx);
      if (!obj)
         return nullValue;
      if (!typeData->isClassOf(obj))
         hx::BadCast();
      return obj;
   }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (checked)
      {
         Dynamic val = checkedObject(ctx);
         BCR_CHECK;
         return op==castBool ? (int)(bool)val : (int)val;
      }
      if (op==castBool)
         return (bool)value->runInt(ctx);
      return value->runInt(ctx);
   }

   double runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (checked)
      {
         Dynamic val = checkedObject(ctx);
         BCR_CHECK;
         return val;
      }
      return value->runFloat(ctx);
   }

   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (checked)
      {
         hx::Object *o = checkedObject(ctx);
         BCR_CHECK;
         return o ? o->toString() : String();
      }
      switch(op)
      {
         case castInt:
            return String( value->runInt(ctx) );
         case castFloat:
            return String( value->runFloat(ctx) );
         case castBool:
            return String( (bool)value->runInt(ctx) );
         default:
            break;
      }
      hx::Object *o = runObject(ctx);
      return o ? o->toString() : String();
   }


   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (checked)
         return checkedObject(ctx);
      if (op==castInt)
         return Dynamic(value->runInt(ctx)).mPtr;
      else if (op==castFloat)
         return Dynamic(value->runFloat(ctx)).mPtr;
      else if (op==castBool)
         return Dynamic((bool)value->runInt(ctx)).mPtr;
      else if (op==castString)
         return Dynamic(value->runString(ctx)).mPtr;

      hx::Object *obj = value->runObject(ctx);
      if (op==castInstance)
      {
         if (!typeData->canCast(obj))
            hx::BadCast();
         return obj;
      }
      else if (!obj)
         return 0;

      if (op==castDynamic)
         return obj;

      return DynamicToArrayType(obj, arrayType);
   }

   const char *getName() HXCPP_OVERRIDE { return "CastExpr"; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      value = value->link(inModule);

      if (op==castNOP)
      {
         CppiaExpr *result = value;
         delete this;
         return result;
      }

      if (op==castInstance)
      {
         typeData = inModule.types[typeId];
         checked = true;
         if (typeData->isFloat)
            op=castFloat;
         else if (typeData->name==HX_CSTRING("Int"))
            op=castInt;
         else if (typeData->name==HX_CSTRING("Bool"))
            op=castBool;
         else if (typeData->name==HX_CSTRING("String"))
            op=castString;
         else
         {
            checked = false;
            return this;
         }
         nullValue = op==castInt || op==castFloat ? Dynamic(0).mPtr :
                     op==castBool ? Dynamic(false).mPtr : 0;

         // A value whose static type already passes needs no check
         ExprType from = value->getType();
         bool isBool = from==etInt && value->isBoolInt();
         if ( (op==castFloat && (from==etFloat || (from==etInt && !isBool))) ||
              (op==castInt && from==etInt && !isBool) ||
              (op==castBool && isBool) ||
              (op==castString && from==etString) )
            checked = false;
      }

      if (op==castDynamic || op==castInt || op==castBool || op==castFloat || op==castString )
      {
         return this;
         //CppiaExpr *replace = value;
         //delete this;
         //return replace;
      }
      if (op==castDataArray)
      {
         TypeData *t = inModule.types[typeId];
         arrayType = t->arrayType;
         if (arrayType==arrNotArray)
         {
            CPPIALOG("Cast to %d, %s\n", typeId, t->name.out_str());
            throw "Data cast to non-array";
         }
      }
      else if (op==castDynArray)
      {
         arrayType = arrAny;
      }
      else
         arrayType = arrObject;
      return this;
   }

   #ifdef CPPIA_JIT

   static hx::Object * SLJIT_FUNC callDynamicToArrayType(hx::Object *inObj, int inToType )
   {
      TRY_NATIVE
      return DynamicToArrayType(inObj, (ArrayType)inToType);
      CATCH_NATIVE
      return 0;
   }


   static hx::Object * SLJIT_FUNC safeCast(hx::Object *obj, TypeData *typeData )
   {
      if (!typeData->canCast(obj))
      {
         CppiaCtx::getCurrent()->exception = HX_INVALID_CAST.mPtr;
         __hx_stack_set_last_exception();
         return 0;
      }

      return obj;
   }

   static hx::Object * SLJIT_FUNC safeBasicCast(hx::Object *obj, CastExpr *inCast )
   {
      if (!obj)
         return inCast->nullValue;
      if (!inCast->typeData->isClassOf(obj) )
      {
         CppiaCtx::getCurrent()->exception = HX_INVALID_CAST.mPtr;
         __hx_stack_set_last_exception();
         return 0;
      }
      return obj;
   }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      if (checked)
      {
         value->genCode(compiler, sJitTemp0.as(jtPointer), etObject);
         // An Int box passes a cast to Int, and an Int or a Float box one to Float,
         //  as isClassOf says, and gives its value in line. Anything else, null
         //  included, takes safeBasicCast
         std::vector<JumpId> done;
         JumpId isNull = 0;
         JumpId notNumber = 0;
         bool inLine = (op==castInt || op==castFloat) && (destType==etInt || destType==etFloat || destType==etObject);
         if (inLine)
         {
            isNull = compiler->compare(cmpP_ZERO, sJitTemp0.as(jtPointer), (void *)0);
            compiler->move(sJitTemp1.as(jtPointer), sJitTemp0.star(jtPointer));
            JumpId notInt = compiler->compare(cmpP_NOT_EQUAL, sJitTemp1.as(jtPointer), JitVal(gIntBoxVTable));
            if (destType==etObject)
               compiler->move(inDest.as(jtPointer), sJitTemp0.as(jtPointer));
            else
               compiler->convert(sJitTemp0.star(jtInt, gIntBoxValueOffset), etInt, inDest, destType);
            done.push_back( compiler->jump() );
            compiler->comeFrom(notInt);
            if (op==castFloat)
            {
               notNumber = compiler->compare(cmpP_NOT_EQUAL, sJitTemp1.as(jtPointer), JitVal(gFloatBoxVTable));
               if (destType==etObject)
                  compiler->move(inDest.as(jtPointer), sJitTemp0.as(jtPointer));
               else
                  compiler->convert(sJitTemp0.star(jtFloat, gFloatBoxValueOffset), etFloat, inDest, destType);
               done.push_back( compiler->jump() );
               compiler->comeFrom(notNumber);
            }
            compiler->comeFrom(isNull);
         }
         compiler->callNative( (void *)safeBasicCast, sJitTemp0, (void *)this );
         compiler->checkException();
         if (destType!=etNull && destType!=etVoid)
            compiler->convertReturnReg(etObject, inDest, destType);
         jumpsHere(compiler, done);
         return;
      }

      // An unused cast that cannot fail is only its value. A cast to a class or
      //  interface still checks, and an array conversion still runs, as the
      //  interpreter's do
      if ((destType==etNull || destType==etVoid) && op!=castInstance && op!=castDataArray && op!=castDynArray)
      {
         value->genCode(compiler);
         return;
      }

      if (op==castInt)
      {
         if (destType==etInt)
            value->genCode(compiler, inDest, destType);
         else
         {
            value->genCode(compiler, sJitTemp0, etInt);
            compiler->convert(sJitTemp0, etInt, inDest, destType);
         }
      }
      else if (op==castFloat)
      {
         if (destType==etFloat)
            value->genCode(compiler, inDest, destType);
         else
         {
            value->genCode(compiler, sJitTempF0, etFloat);
            compiler->convert(sJitTempF0, etFloat, inDest, destType);
         }
      }
      else if (op==castString)
      {
         if (destType==etString)
            value->genCode(compiler, inDest, destType);
         else
         {
            JitTemp temp(compiler,jtString);
            value->genCode(compiler, temp, etString);
            compiler->convert(temp, etString, inDest, destType );
         }
      }
      else if (op==castBool)
      {
         value->genCode(compiler, sJitTemp0, etInt);

         JumpId isZero = compiler->compare(cmpI_EQUAL,sJitTemp0.as(jtInt),(int)0);
         if (destType==etInt)
            compiler->move(inDest.as(jtInt),1);
         else if (destType==etObject)
            compiler->move(inDest.as(jtPointer),(void *)Dynamic(true).mPtr);
         else
         {
            compiler->move(inDest.as(jtInt),String(true).length);
            compiler->move(inDest.as(jtPointer)+StringOffset::Ptr,(void *)String(true).raw_ptr());
         }
         JumpId done = compiler->jump();

         compiler->comeFrom(isZero);

         if (destType==etInt)
            compiler->move(inDest.as(jtInt),0);
         else if (destType==etObject)
            compiler->move(inDest,(void *)Dynamic(false).mPtr);
         else
         {
            compiler->move(inDest.as(jtInt),String(false).length);
            compiler->move(inDest.as(jtPointer)+StringOffset::Ptr,(void *)String(false).raw_ptr());
         }
         compiler->comeFrom(done);
      }
      else if (op==castInstance)
      {
         value->genCode(compiler, sJitTemp0.as(jtPointer), etObject);
         compiler->callNative( (void *)safeCast, sJitTemp0, (void *)typeData );
         compiler->checkException();
         compiler->convertReturnReg(etObject, inDest, destType);
      }
      else if (op==castDynamic)
      {
         if (destType==etObject)
            value->genCode(compiler, inDest, destType);
         else if (destType==etString)
         {
            value->genCode(compiler, inDest, etString);
         }
         else
         {
            JitTemp o(compiler,jtPointer);
            value->genCode(compiler, o, etObject);
            compiler->convert(o,etObject, inDest, destType);
         }
      }
      else
      {
         value->genCode(compiler, sJitArg0, etObject);
         JumpId notNull = compiler->compare(cmpP_NOT_ZERO, sJitArg0.as(jtPointer), (void *)0);
         compiler->returnNull(inDest, destType);
         JumpId returnedNull = compiler->jump();

         compiler->comeFrom(notNull);
         compiler->callNative( (void *)callDynamicToArrayType, sJitArg0.as(jtPointer), (int)arrayType );
         compiler->checkException();
         compiler->convertReturnReg(etObject, inDest, destType);
         compiler->comeFrom(returnedNull);
      }
   }
   #endif
};


struct ToInterface : public CppiaDynamicExpr
{
   int       fromTypeId;
   int       toTypeId;
   CppiaExpr *value;
   bool      useNative;
   bool      array;
   HaxeNativeInterface *interfaceInfo;
   void      **cppiaVTable;
   TypeData *toType;


   ToInterface(CppiaStream &stream,bool inArray)
   {
      toTypeId = stream.getInt();
      array = inArray;
      fromTypeId = array ? 0 : stream.getInt();
      value = createCppiaExpr(stream);
      interfaceInfo = 0;
      useNative = false;
      cppiaVTable = 0;
      toType = 0;
   }

   const char *getName() HXCPP_OVERRIDE { return array ? "ToInterfaceArray" : "ToInterface"; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      DBGLOG("Api 330 - no cast required\n");
      CppiaExpr *linked = value->link(inModule);
      delete this;
      return linked;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { return 0; }
};


#ifdef CPPIA_JIT
static void *SLJIT_FUNC createArrayBool(int n) { return (Array_obj<bool>::__new(n,n)).mPtr; }
static void *SLJIT_FUNC createArrayUChar(int n) { return (Array_obj<unsigned char>::__new(n,n)).mPtr; }
static void *SLJIT_FUNC createArrayInt(int n) { return (Array_obj<int>::__new(n,n)).mPtr; }
static void *SLJIT_FUNC createArrayFloat(int n) { return (Array_obj<Float>::__new(n,n)).mPtr; }
static void *SLJIT_FUNC createArrayFloat32(int n) { return (Array_obj<float>::__new(n,n)).mPtr; }
static void *SLJIT_FUNC createArrayString(int n) { return (Array_obj<String>::__new(n,n)).mPtr; }
static void *SLJIT_FUNC createArrayObject(int n) { return (Array_obj<Dynamic>::__new(n,n)).mPtr; }
static void *SLJIT_FUNC createArrayAny(int n) {
  return (cpp::VirtualArray_obj::__new(n,n)).mPtr;
}
static void SLJIT_FUNC varraySetInt(cpp::VirtualArray_obj *varray, int i, int value) { varray->init(i,value); }
static void SLJIT_FUNC varraySetBool(cpp::VirtualArray_obj *varray, int i, int value) { varray->init(i,(bool)value); }
static void SLJIT_FUNC varraySetObject(cpp::VirtualArray_obj *varray, int i, hx::Object *value) { varray->init(i,Dynamic(value)); }
static void SLJIT_FUNC varraySetString(cpp::VirtualArray_obj *varray, int i, String *value) { varray->init(i,JitLoad(value)); }
static void SLJIT_FUNC varraySetFloat(cpp::VirtualArray_obj *varray, int i, double *value) { varray->init(i,JitLoad(value)); }

static void *SLJIT_FUNC runConstructor(void *inConstructor,  Array_obj<Dynamic> *inArgs)
{
   TRY_NATIVE
   return (((hx::ConstructArgsFunc)inConstructor)(inArgs)).mPtr;
   CATCH_NATIVE
   return 0;
}
static void * SLJIT_FUNC getScriptVTable(hx::Object *inObject)
{
   return inObject->__GetScriptVTable();
}

/*
static void *SLJIT_FUNC runCreateInstance(CppiaCtx *ctx, CppiaClassInfo *info,  Array_obj<Dynamic> *inArgs)
{
   TRY_NATIVE
   Array<Dynamic> args(inArgs);
   void *result = info->createInstance(ctx, args);
   return result;
   CATCH_NATIVE
   return 0;
}
*/

static void *SLJIT_FUNC allocHaxe(CppiaCtx *inCtx, CppiaClassInfo *inInfo )
{
   Expressions empty;
   return inInfo->createInstance(inCtx,empty,false);
}

#endif


// Whether the host class, by its reflected fields, has no field of this name.
//  A class that lists no fields at all says nothing either way
static bool hostLacksField(hx::Class inClass, const String &inName, bool inStatic)
{
   if (!inClass.mPtr)
      return false;
   Array<String> fields = inStatic ? inClass->GetClassFields() : inClass->GetInstanceFields();
   return fields.mPtr && fields->length>0 && fields->Find(inName)<0;
}

// Stands for a field the host does not have, so that linking can go on past
//  it, also when the script assigns to it. The module fails to load, so this
//  never runs
struct LinkMissExpr : public CppiaDynamicExpr
{
   LinkMissExpr(const CppiaExpr *inSrc) : CppiaDynamicExpr(inSrc) { }
   const char *getName() HXCPP_OVERRIDE { return "LinkMissExpr"; }
   CppiaExpr *makeSetter(AssignOp op,CppiaExpr *inValue) HXCPP_OVERRIDE { return this; }
   CppiaExpr *makeCrement(CrementOp inOp) HXCPP_OVERRIDE { return this; }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Throw( HX_CSTRING("Could not link") );
      return 0;
   }
};


struct NewExpr : public CppiaDynamicExpr
{
   int classId;
   TypeData *type;
   Expressions args;
	hx::ConstructArgsFunc constructor;


   NewExpr(CppiaStream &stream)
   {
      classId = stream.getTypeId();
      constructor = 0;
      ReadExpressions(args,stream);
   }

   const char *getName() HXCPP_OVERRIDE { return "NewExpr"; }
   ArrayType getArrayType() HXCPP_OVERRIDE { return type->arrayType; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      type = inModule.types[classId];
      if (!type->cppiaClass && type->haxeClass.mPtr)
         constructor = type->haxeClass.mPtr->mConstructArgs;

      // Nothing to construct: runObject and genCode would dereference the null cppiaClass,
      // or a script interface's null haxeBase. The module never runs: linking goes on to
      // find anything else missing
      if (!type->arrayType && !constructor && (!type->cppiaClass || !type->cppiaClass->haxeBase))
         inModule.linkMiss(this, std::string("new ") + type->name.c_str());

      LinkExpressions(args,inModule);
      return this;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (type->arrayType)
      {
         int size = 0;
         if (args.size()==1)
            size = args[0]->runInt(ctx);
         switch(type->arrayType)
         {
            case arrBool:
               return Array_obj<bool>::__new(size,size).mPtr;
            case arrUnsignedChar:
               return Array_obj<unsigned char>::__new(size,size).mPtr;
            case arrInt:
               return Array_obj<int>::__new(size,size).mPtr;
            case arrFloat:
               return Array_obj<Float>::__new(size,size).mPtr;
            case arrFloat32:
               return Array_obj<float>::__new(size,size).mPtr;
            case arrString:
               return Array_obj<String>::__new(size,size).mPtr;
            case arrAny:
               return cpp::VirtualArray_obj::__new(size,size).mPtr;
            case arrObject:
               return Array_obj<Dynamic>::__new(size,size).mPtr;
            default:
               return 0;
         }
      }
      else if (constructor)
      {
         int n = args.size();
         Array< Dynamic > argList = Array_obj<Dynamic>::__new(n,n);
         for(int a=0;a<n;a++)
            argList->__unsafe_set(a, Dynamic(args[a]->runObject(ctx)));

          return constructor(argList).mPtr;
      }
      else
      {
         return type->cppiaClass->createInstance(ctx,args);
      }

      CPPIALOG("Can't create non haxe type\n");
      return 0;
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      if (type->arrayType)
      {
         void *func = 0;
         switch(type->arrayType)
         {
            case arrBool:         func = (void *)createArrayBool; break;
            case arrUnsignedChar: func = (void *)createArrayUChar; break;
            case arrInt:func = (void *)createArrayInt; break;
            case arrFloat:func = (void *)createArrayFloat; break;
            case arrFloat32:func = (void *)createArrayFloat32; break;
            case arrString:func = (void *)createArrayString; break;
            case arrAny:func = (void *)createArrayAny; break;
            case arrObject:func = (void *)createArrayObject; break;
            default:
               CPPIALOG("Unknown array creation\n");
               return;
         }

         if (args.size()==1)
         {
            args[0]->genCode(compiler, sJitTemp0, etInt);
            compiler->callNative(func,sJitTemp0.as(jtInt));
         }
         else
            compiler->callNative(func,(int)0);
         compiler->convert(sJitReturnReg, etObject, inDest, destType);
      }
      else if (constructor)
      {
         int n = args.size();
         JitTemp argList(compiler,jtPointer);
         compiler->callNative((void *)createArrayObject,n);
         compiler->move(argList, sJitReturnReg);
         for(int a=0;a<n;a++)
         {
            args[a]->genCode(compiler, sJitTemp2, etObject);

            compiler->move(sJitTemp0, argList);
            compiler->move(sJitTemp1, sJitTemp0.star(jtPointer, ArrayBase::baseOffset()));
            compiler->move(sJitTemp1.star(jtPointer,a*sizeof(void *)), sJitTemp2.as(jtPointer) );
         }

         compiler->callNative( (void *)runConstructor, (void *)constructor, argList );
         compiler->checkException();
         compiler->convert(sJitReturnReg, etObject, inDest, destType);
      }
      else
      {
         CppiaClassInfo *info = type->cppiaClass;
         // return info->createInstance(ctx,args);

         #ifdef HXCPP_GC_NURSERY
         if (info->dynamicFunctions.size()==0)
         {
            int size = info->haxeBase->mDataOffset + info->extraData;
            // sJitCtx = alloc
            // sJitReturnReg = alloc->spaceFirst - will be the result if all goes well
            compiler->move(sJitReturnReg, sJitCtx.star(jtPointer, offsetof(hx::StackContext,spaceFirst) ) );

            #ifdef HXCPP_ALIGN_ALLOC
            // As ImmixAllocator::alloc: skip 4 bytes to align the object, which the nursery scan expects
            compiler->bitOp(bitOpAnd, sJitTemp1.as(jtInt), sJitReturnReg.as(jtInt), (int)4 );
            compiler->add(sJitReturnReg.as(jtPointer), sJitReturnReg.as(jtPointer), sJitTemp1.as(jtPointer) );
            #endif

            // sJitTemp1 = end = spaceFirst + size + sizeof(int)
            compiler->add(sJitTemp1.as(jtPointer), sJitReturnReg.as(jtPointer), (int)(size + sizeof(int) ) );

            JumpId inRange = compiler->compare(cmpP_LESS_EQUAL, sJitTemp1, sJitCtx.star(jtPointer, offsetof(hx::StackContext,spaceOversize) ) );

            // Not in range ...
               compiler->callNative((void *)allocHaxe, sJitCtx, (void *)info );

               JumpId allocCallDone = compiler->jump();
            // In range
               compiler->comeFrom(inRange);

               // alloc->spaceStart = end;
               compiler->move( sJitCtx.star(jtPointer, offsetof(hx::StackContext,spaceFirst)), sJitTemp1.as(jtPointer) );

               // sJitReturnReg = buffer

               // buffer[-1] = size | container: marking an instance marks its module
               compiler->move( sJitReturnReg.star(etInt,-sizeof(int)), (int)( size | IMMIX_ALLOC_IS_CONTAINER) );

               // Set class vtable
               compiler->move(sJitReturnReg.star(jtPointer), (void *) info->getHaxeBaseVTable() );

               // Set script vtable
               compiler->move(sJitReturnReg.star(jtPointer, (int)(info->haxeBase->mDataOffset-sizeof(void *))), (void *) info->vtable );

            // join sJitReturnReg contains return buffer
            compiler->comeFrom(allocCallDone);
         }
         else
         #endif
         {
            compiler->callNative((void *)allocHaxe, sJitCtx, (void *)info );
         }

         // Result is in sJitReturnReg
         if (info->newFunc)
         {
            // Leaves result on frame 'this' slot = return position
            genFunctionCall( info->newFunc->funExpr,compiler, JitVal(), etVoid, false, etVoid, 0, args, sJitReturnReg);

            compiler->convertResult(etObject, inDest, destType);
         }
         else
         {
            compiler->convert(sJitReturnReg, etObject, inDest, destType);
         }
      }

   }
   #endif
};

template<typename T>
inline void SetVal(null &out, const T &value) {  }
template<typename T>
inline void SetVal(int &out, const T &value) { out = value; }
inline void SetVal(int &out, const String &value) { out = 0; }
template<typename T>
inline void SetVal(Float &out, const T &value) { out = value; }
inline void SetVal(Float &out, const String &value) { out = 0; }
template<typename T>
inline void SetVal(String &out, const T &value) { out = String(value); }
template<typename T>
inline void SetVal(Dynamic &out, const T &value) { out = value; }

//template<typname RETURN>
struct CallHaxe : public CppiaExpr
{
   Expressions args;
   CppiaExpr *thisExpr;
   ScriptNamedFunction function;
   ExprType returnType;
   bool   isStatic;
   bool   isSuper;
   // The class the script found the function on, to name it if it cannot link
   String className;
   // For a call on a script class that extends the host class: that class, and
   //  the method's slot in its script vtable, where a script override would be
   CppiaClassInfo *receiverClass;
   int    hostSlot;
   // The method's typed entries, which jitted code calls with the object and the
   //  arguments in registers: one calling it virtually, as the stub does, and one
   //  calling the host class's own, as the super stub does
   void   *virtualEntry;
   void   *superEntry;
   // A static function's typed entry, which takes the arguments in registers
   void   *staticEntry;

   CallHaxe(CppiaExpr *inSrc,ScriptNamedFunction inFunction, CppiaExpr *inThis, Expressions &ioArgs, bool inIsStatic=false, bool inIsSuper = false, String inClassName = String() )
       : CppiaExpr(inSrc)
   {
      args.swap(ioArgs);
      thisExpr = inThis;
      function = inFunction;
      isStatic = inIsStatic;
      isSuper = inIsSuper;
      className = inClassName;
      receiverClass = 0;
      hostSlot = -1;
      virtualEntry = 0;
      superEntry = 0;
      staticEntry = 0;
      // Set before link: an expression linking this call can ask its type
      // first, and a call with the wrong argument count links no further
      returnType = etObject;
      if (function.signature)
         switch(function.signature[0])
         {
            case sigBool:
            case sigInt:
               returnType = etInt; break;
            case sigFloat: returnType = etFloat; break;
            case sigString: returnType = etString; break;
            case sigVoid: returnType = etVoid; break;
            default: ;
         }
   }

   // The typed entry of the static function inFunction, its Dynamic wrapper
   void setStaticEntry(hx::Object *inFunction)
   {
      #ifdef HX_SCRIPT_STATIC_STUBS
      void *entry = 0;
      const char *signature = 0;
      if (isStatic && inFunction && function.signature && FindScriptStaticEntry(inFunction, entry, signature) &&
            !strcmp(signature, function.signature))
         staticEntry = entry;
      #endif
   }

   // The typed entries of the method, found on the host class inHostClass
   void setEntries(HaxeNativeClass *inHostClass)
   {
      if (!inHostClass || isStatic || !function.name || !function.signature)
         return;
      const ScriptMethodEntry *entry = inHostClass->findMethodEntry(function.name, function.signature);
      if (entry)
      {
         virtualEntry = entry->virtualEntry;
         superEntry = entry->superEntry;
      }
   }

   // A call of a host method on a script class whose host class is inHostClass
   void setReceiver(CppiaClassInfo *inClass, HaxeNativeClass *inHostClass)
   {
      if (!inClass || !inHostClass || isStatic || isSuper || !function.superExecute || !function.name)
         return;
      std::vector<std::string> table;
      inHostClass->addVtableEntries(table);
      for(int i=0;i<table.size();i++)
         if (table[i]==function.name)
         {
            receiverClass = inClass;
            hostSlot = i;
            return;
         }
   }

   ExprType getType() HXCPP_OVERRIDE { return returnType; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      int hostArgs = (int)strlen(function.signature) - 1;
      if (hostArgs != args.size())
      {
         // A script built against another version of the host: name the
         // function with the other things the module is missing
         std::string what = isStatic ? "static function " : "";
         if (className.raw_ptr())
            what += std::string(className.utf8_str()) + ".";
         what += function.name ? function.name : "?";
         what += " with " + std::to_string(args.size()) + " argument" + (args.size()==1 ? "" : "s") +
                 ": the host's takes " + std::to_string(hostArgs);
         inModule.linkMiss(this, what);
         if (thisExpr)
            thisExpr = thisExpr->link(inModule);
         LinkExpressions(args,inModule);
         return this;
      }
      for(int i=0;i<args.size()+1;i++)
      {
         switch(function.signature[i])
         {
            case sigInt: case sigBool: case sigFloat: case sigString: case sigObject:
               break; // Ok
            case sigVoid:
               if (i==0) // return void ok
                  break;
               // fallthough
            default:
               throw "Bad haxe signature";
         }
      }

      if (thisExpr)
         thisExpr = thisExpr->link(inModule);
      LinkExpressions(args,inModule);

      return this;
   }


   bool isBoolInt() HXCPP_OVERRIDE { return function.signature[0]==sigBool; }

   const char *getName() HXCPP_OVERRIDE { return "CallHaxe"; }

   template<typename T>
   void run(CppiaCtx *ctx,T &outValue)
   {
      unsigned char *pointer = ctx->pointer;
      ctx->pushObject(isStatic ? 0: thisExpr ? thisExpr->runObject(ctx) : ctx->getThis(false));
      BCR_VCHECK;

      const char *s = function.signature+1;
      for(int a=0;a<args.size();a++)
      {
         CppiaExpr *arg = args[a];
         switch(*s++)
         {
            case sigInt:
            case sigBool:
               ctx->pushInt( arg->runInt(ctx) ); break;
            case sigFloat: ctx->pushFloat( arg->runFloat(ctx) ); break;
            case sigString: ctx->pushString( arg->runString(ctx) ); break;
            case sigObject: ctx->pushObject( arg->runObject(ctx) ); break;
            default: ;// huh?
         }
         BCR_VCHECK;
      }

      AutoStack a(ctx,pointer);
      if (isSuper)
         function.superExecute(ctx);
      else
         function.execute(ctx);

      #ifdef DEBUG_RETURN_TYPE
      gLastRet = returnType;
      #endif
      if (sizeof(outValue)>0)
      {
         if (returnType == etInt)
            SetVal(outValue,ctx->getInt());
         else if (returnType == etFloat)
            SetVal(outValue,ctx->getFloat());
         else if (returnType == etString)
            SetVal(outValue,ctx->getString());
         else if (returnType == etObject)
            SetVal(outValue,ctx->getObject());
      }
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      null val;
      run(ctx,val);
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int val;
      run(ctx,val);
      return val;
   }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      Float val;
      run(ctx,val);
      return val;
   }
   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      String val;
      run(ctx,val);
      return val;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (isBoolInt())
      {
         int val;
         run(ctx,val);
         return Dynamic( val!=0 ).mPtr;
      }
      else
      {
        Dynamic val;
        run(ctx,val);
        return val.mPtr;
      }
   }

   #ifdef CPPIA_JIT
   static void SLJIT_FUNC tryCallHaxe( void (SLJIT_FUNC *func)(StackContext *), StackContext *ctx )
   {
      TRY_NATIVE
      func(ctx);
      CATCH_NATIVE
   }

   // Calls a typed entry with this and the arguments, which are in the frame at
   //  framePos, in the registers their kinds take: this already in sJitTemp0 with
   //  inThisInReg. With inResultInFrame it leaves the result in the frame there,
   //  where a stub leaves one, and otherwise in the register the entry returns it in
   void genEntryCall(CppiaCompiler *compiler, void *inEntry, int framePos, bool inWithThis=true, bool inThisInReg=false, bool inResultInFrame=true)
   {
      const char *sig = function.signature;
      int ints = 0;
      int floats = 0;
      int pos = framePos;
      int argTypes = 0;
      // A static's entry takes no object, and its frame's slot for this is empty
      int index = 1;
      if (inWithThis)
      {
         argTypes |= SLJIT_ARG_VALUE(SLJIT_ARG_TYPE_P, index++);
         if (inThisInReg)
            ints++;
         else
            compiler->move(JitReg(SLJIT_R(ints++),jtPointer), JitFramePos(pos).as(jtPointer));
      }
      pos += sizeof(hx::Object *);
      for(int a=1; sig[a]; a++)
      {
         switch(sig[a])
         {
            case sigInt:
            case sigBool:
               compiler->move(JitReg(SLJIT_R(ints++),jtInt), JitFramePos(pos).as(jtInt));
               argTypes |= SLJIT_ARG_VALUE(SLJIT_ARG_TYPE_32, index++);
               pos += sizeof(int);
               break;
            case sigFloat:
               compiler->move(JitReg(SLJIT_FR(floats++),jtFloat), JitFramePos(pos).as(jtFloat));
               argTypes |= SLJIT_ARG_VALUE(SLJIT_ARG_TYPE_F64, index++);
               pos += sizeof(double);
               break;
            default:
               compiler->move(JitReg(SLJIT_R(ints++),jtPointer), JitFramePos(pos).as(jtPointer));
               argTypes |= SLJIT_ARG_VALUE(SLJIT_ARG_TYPE_P, index++);
               pos += sizeof(hx::Object *);
         }
      }
      switch(sig[0])
      {
         case sigInt: case sigBool: argTypes |= SLJIT_ARG_RETURN(SLJIT_ARG_TYPE_32); break;
         case sigFloat: argTypes |= SLJIT_ARG_RETURN(SLJIT_ARG_TYPE_F64); break;
         case sigObject: argTypes |= SLJIT_ARG_RETURN(SLJIT_ARG_TYPE_P); break;
         default: argTypes |= SLJIT_ARG_RETURN(SLJIT_ARG_TYPE_RET_VOID);
      }
      compiler->callNativeArgs(inEntry, argTypes, ints, floats);
      if (!inResultInFrame)
         return;
      switch(sig[0])
      {
         case sigInt: case sigBool: compiler->move(JitFramePos(framePos).as(jtInt), sJitReturnReg.as(jtInt)); break;
         case sigFloat: compiler->move(JitFramePos(framePos).as(jtFloat), sJitTempF0); break;
         case sigObject: compiler->move(JitFramePos(framePos).as(jtPointer), sJitReturnReg.as(jtPointer)); break;
         default: ;
      }
   }

   // The result an entry left in its return register, converted as
   //  genFunctionResult converts one a stub left in the frame
   void genEntryResult(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType)
   {
      compiler->checkException();
      if (destType==etVoid || destType==etNull)
         return;
      switch(function.signature[0])
      {
         case sigInt: case sigBool:
            compiler->convert(sJitReturnReg.as(jtInt), etInt, inDest, destType, isBoolInt());
            break;
         case sigFloat:
            compiler->convert(sJitTempF0, etFloat, inDest, destType);
            break;
         case sigObject:
            compiler->convert(sJitReturnReg.as(jtPointer), etObject, inDest, destType);
            break;
         default: ;
      }
   }

   // Whether a typed entry can take this call: no String, and at most three
   //  arguments, or four for a static, whose entry takes no object
   bool entryTakes() const
   {
      const char *sig = function.signature;
      if (!sig || strlen(sig)>(isStatic ? 5 : 4))
         return false;
      for(const char *s=sig; *s; s++)
         if (*s==sigString)
            return false;
      return true;
   }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      int framePos = compiler->getCurrentFrameSize();

      void *func = (void *) ( isSuper ? function.superExecute : function.execute);
      // The typed entry for the call as written: the host's own for a super call
      bool entries = entryTakes();
      void *entry = !entries ? 0 : isStatic ? staticEntry : isSuper ? superEntry : virtualEntry;

      // The script class's objects are host objects of one C++ class, whose method
      //  checks the script vtable for an override before it runs the host's. An
      //  object of that class whose script classes do not override the method has
      //  the host's called directly, as a super call calls it
      void *hostVTable = receiverClass && hostSlot>=0 ? receiverClass->getHaxeBaseVTable() : 0;

      // Where every way the call can go is a typed entry, no stub reads the frame:
      //  the context's frame stays as it is, the result stays in the register the
      //  entry gives it in, and with no arguments to evaluate first, this goes
      //  straight into the register the entry takes it in
      bool onlyEntries = entry && (!hostVTable || superEntry);
      bool thisInReg = onlyEntries && !isStatic && args.size()==0;

      // Push this ...
      if (thisInReg)
      {
         if (thisExpr)
            thisExpr->genCode(compiler, sJitTemp0.as(jtPointer), etObject);
         else
            compiler->move(sJitTemp0.as(jtPointer), sJitThis);
      }
      else if (thisExpr)
         thisExpr->genCode(compiler, JitFramePos(framePos), etObject);
      else if (isStatic)
         compiler->move(JitFramePos(framePos), (void *)0);
      else
         compiler->move(JitFramePos(framePos), sJitThis);
      compiler->addFrame(etObject);


      // Push args...
      const char *s = function.signature+1;
      for(int a=0;a<args.size();a++)
      {
         CppiaExpr *arg = args[a];
         ExprType argType = etNull;
         switch(*s++)
         {
            case sigBool:
            case sigInt:
               argType = etInt; break;
            case sigFloat: argType = etFloat; break;
            case sigString: argType = etString; break;
            case sigObject: argType = etObject; break;
            default: ;// huh?
         }

         if (argType!=etNull)
         {
            args[a]->genCode( compiler, JitFramePos( compiler->getCurrentFrameSize() ).as( getJitType(argType)), argType );
            compiler->addFrame(argType);
         }
      }

      compiler->restoreFrameSize(framePos);
      // Store new frame in context, for a stub
      if (!onlyEntries)
         compiler->add( sJitCtxFrame, sJitFrame.as(jtPointer), JitVal(framePos) );

      if (hostVTable)
      {
         // this stays in sJitTemp0 on each way below
         if (!thisInReg)
            compiler->move(sJitTemp0.as(jtPointer), JitFramePos(framePos).as(jtPointer));
         JumpId isNull = compiler->compare(cmpP_EQUAL, sJitTemp0.as(jtPointer), (void *)0);
         JumpId otherClass = compiler->compare(cmpP_NOT_EQUAL, sJitTemp0.star(jtPointer, 0), hostVTable);
         compiler->move(sJitTemp1.as(jtPointer), sJitTemp0.star(jtPointer, receiverClass->getScriptVTableOffset()));
         JumpId overridden = compiler->compare(cmpP_NOT_EQUAL, sJitTemp1.star(jtPointer, hostSlot*(int)sizeof(void *)), (void *)0);
         if (entries && superEntry)
            genEntryCall(compiler, superEntry, framePos, true, true, !onlyEntries);
         else
            compiler->callNative( (void *)tryCallHaxe, JitVal((void *)function.superExecute), sJitCtx );
         JumpId called = compiler->jump();
         compiler->comeFrom(isNull);
         compiler->comeFrom(otherClass);
         compiler->comeFrom(overridden);
         if (entry)
            genEntryCall(compiler, entry, framePos, true, true, !onlyEntries);
         else
            compiler->callNative( (void *)tryCallHaxe, JitVal(func), sJitCtx );
         compiler->comeFrom(called);
      }
      else if (entry)
         genEntryCall(compiler, entry, framePos, !isStatic, thisInReg, !onlyEntries);
      else
         compiler->callNative( (void *)tryCallHaxe, JitVal(func), sJitCtx );

      if (onlyEntries)
         genEntryResult(compiler, inDest, destType);
      else
         genFunctionResult(compiler, inDest, destType, returnType, isBoolInt());
   }

   #endif
};

struct CallStatic : public CppiaExpr
{
   int classId;
   int fieldId;
   Expressions args;

   CallStatic(CppiaStream &stream)
   {
      classId = stream.getTypeId();
      fieldId = stream.getStringId();
      ReadExpressions(args,stream);
   }

   const char *getName() HXCPP_OVERRIDE { return "CallStatic"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {

      TypeData *type = inModule.types[classId];
      String field = inModule.strings[fieldId];

      CppiaExpr *replace = 0;
      if (type->cppiaClass)
      {
         ScriptCallable *func = (ScriptCallable *)type->cppiaClass->findFunction(true,fieldId);
         if (!func)
         {
            CPPIALOG("Could not find static function %s in %s\n", field.out_str(), type->name.out_str());
         }
         else
         {
            replace = new CallFunExpr( this, 0, func, args, false );
         }
      }

      if (!replace && type->haxeClass.mPtr)
      {
         // A host interface has a class but no script glue, and only a
         //  malformed file calls a static on one
         ScriptNamedFunction func = type->haxeBase ? type->haxeBase->findStaticFunction(field) : ScriptNamedFunction();
         if (!func.signature)
            func = HaxeNativeClass::findScriptCall(type->haxeClass, field, true);
         if (func.signature)
         {
            //CPPIALOG(" found function %s\n", func.signature );
            CallHaxe *call = new CallHaxe( this, func, 0, args, true, false, type->name );
            #ifdef HX_SCRIPT_STATIC_STUBS
            // The wrapper registers the function's typed entry as it is asked for
            Dynamic wrapper = type->haxeClass.mPtr->__Field( field, HX_PROP_NEVER );
            call->setStaticEntry(wrapper.mPtr);
            #endif
            replace = call;
         }
         else
         {
            //const StaticInfo *info = type->haxeClass->GetStaticStorage(field);
            //CPPIALOG("INFO %s -> %p\n", field.out_str(),  info);
            // TODO - create proper glue for static functions
            Dynamic func = type->haxeClass.mPtr->__Field( field, HX_PROP_NEVER );
            #ifdef HX_SCRIPT_STATIC_STUBS
            // A function the host gives no binding for, such as one of an abstract's
            //  implementation class, is called through the typed entry its wrapper
            //  registered, as a binding is, when there is one for these arguments
            StackExecute execute = 0;
            const char *signature = 0;
            if (func.mPtr && FindScriptStaticStub(func.mPtr, execute, signature) && (int)strlen(signature)-1==(int)args.size())
            {
               CallHaxe *call = new CallHaxe( this, ScriptNamedFunction(0, execute, signature, true), 0, args, true, false, type->name );
               call->setStaticEntry(func.mPtr);
               replace = call;
            }
            else
            #endif
            if (func.mPtr)
            {
               HaxeNativeClass::callByName(type->name, field);
               replace = new CallDynamicFunction(inModule, this, func, args );
            }
         }
      }

      // TODO - optimise...
      if (!replace && type->name==HX_CSTRING("String") && field==HX_CSTRING("fromCharCode"))
         replace = new CallDynamicFunction(inModule, this, String::fromCharCode_dyn(), args );


      //CPPIALOG(" static call to %s::%s (%d)\n", type->name.out_str(), field.out_str(), type->cppiaClass!=0);
      if (replace)
      {
         delete this;
         replace->link(inModule);
         return replace;
      }

      inModule.linkMiss(this, std::string("static function ") + type->name.c_str() + "." + field.c_str());
      LinkExpressions(args,inModule);
      return this;
   }
};


#ifdef CPPIA_JIT
static hx::Object *nullException = 0;
// HXCPP_CATCH_SEGV turns a null access into an exception thrown from the
// fault handler, but that exception cannot unwind through jitted frames, which
// have no unwind information: it ended the process, on macOS with "terminating
// due to uncaught exception of type Dynamic". So jitted code checks for null
// itself there too.
void genNullReferenceExceptionCheck(CppiaCompiler *compiler, const JitVal &reg)
{
   #if defined(HXCPP_CPPIA_CHECK_POINTER) || defined(HXCPP_CATCH_SEGV)
   if (!nullException)
      nullException = (HX_CSTRING("Null Object Reference")).makePermanentObject();

   JumpId nonNull = compiler->compare(cmpP_NOT_EQUAL, reg.as(jtPointer), (void *)0);
   compiler->move( sJitCtx.star(jtPointer, offsetof(hx::StackContext,exception)), (void *)nullException );
   #ifdef HXCPP_STACK_TRACE
   compiler->callNative( (void *)jitSetLastException );
   #endif
   compiler->addThrow();
   compiler->comeFrom(nonNull);
   #endif
}
#endif



struct CallGetIndex : public CppiaIntExpr
{
   CppiaExpr   *thisExpr;

   CallGetIndex(CppiaExpr *inSrc, CppiaExpr *inThis) : CppiaIntExpr(inSrc)
   {
      thisExpr = inThis;
   }

   const char *getName() HXCPP_OVERRIDE { return "__Index"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      thisExpr = thisExpr->link(inModule);
      return this;
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *obj = thisExpr->runObject(ctx);
      CPPIA_CHECK(obj);
      return static_cast<EnumBase_obj *>(obj)->_hx_getIndex();
   }


   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      thisExpr->genCode(compiler, sJitTemp0, etObject);
      genNullReferenceExceptionCheck(compiler,sJitTemp0);
      if (destType==etInt)
         compiler->move( inDest, sJitTemp0.star( jtInt, offsetof(hx::EnumBase_obj, index) ) );
      else
      {
         compiler->move( sJitTemp0, sJitTemp0.star( jtInt, offsetof(hx::EnumBase_obj, index) ) );
         compiler->convert( sJitTemp0, etInt, inDest, destType );
      }
   }
   #endif
};


struct CallSetField : public CppiaDynamicExpr
{
   CppiaExpr   *thisExpr;
   CppiaExpr   *nameExpr;
   CppiaExpr   *valueExpr;
   CppiaExpr   *isPropExpr;

   CallSetField(CppiaExpr *inSrc, CppiaExpr *inThis, CppiaExpr *inName, CppiaExpr *inValue, CppiaExpr *inProp) :
      CppiaDynamicExpr(inSrc)
   {
      thisExpr = inThis;
      nameExpr = inName;
      valueExpr = inValue;
      isPropExpr = inProp;
   }

   const char *getName() HXCPP_OVERRIDE { return "__SetField"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      thisExpr = thisExpr->link(inModule);
      nameExpr = nameExpr->link(inModule);
      valueExpr = valueExpr->link(inModule);
      isPropExpr = isPropExpr->link(inModule);
      return this;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *obj = thisExpr->runObject(ctx);
      CPPIA_CHECK(obj);
      String name = nameExpr->runString(ctx);
      hx::Object *value = valueExpr->runObject(ctx);
      int isProp = isPropExpr->runInt(ctx);
      return Dynamic(obj->__SetField(name, Dynamic(value), (hx::PropertyAccess)isProp)).mPtr;
   }
};


struct CallGetField : public CppiaDynamicExpr
{
   CppiaExpr   *thisExpr;
   CppiaExpr   *nameExpr;
   CppiaExpr   *isPropExpr;

   CallGetField(CppiaExpr *inSrc, CppiaExpr *inThis, CppiaExpr *inName, CppiaExpr *inProp) : CppiaDynamicExpr(inSrc)
   {
      thisExpr = inThis;
      nameExpr = inName;
      isPropExpr = inProp;
   }

   const char *getName() HXCPP_OVERRIDE { return "__Field"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      thisExpr = thisExpr->link(inModule);
      nameExpr = nameExpr->link(inModule);
      isPropExpr = isPropExpr->link(inModule);
      return this;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *obj = thisExpr->runObject(ctx);
      CPPIA_CHECK(obj);
      String name = nameExpr->runString(ctx);
      int isProp = isPropExpr->runInt(ctx);
      return obj->__Field(name,(hx::PropertyAccess)isProp).asObject();
   }
};


#ifdef CPPIA_JIT
static void SLJIT_FUNC fixReturnType( hx::CppiaCtx *inCtx, int actualType)
{
   void *returnPos = inCtx->frame;

   Dynamic result;
   switch(actualType)
   {
      case etInt: result = *(int *)returnPos; break;
      case etFloat: result = *(double *)returnPos; break;
      case etString: result = *(String *)returnPos; break;
   }
   *(hx::Object **)returnPos = result.mPtr;
}
#endif



#ifdef CPPIA_JIT
// A call through a script vtable, with the function in sJitTemp1: its compiled code,
// compiled first under the lazy JIT when it has none yet
static void genVTableCall(CppiaCompiler *compiler)
{
   if (gLazyJit)
   {
      compiler->move( sJitTemp2.as(jtPointer), sJitTemp1.star(jtPointer, offsetof(ScriptCallable,compiled)) );
      genLazyCall(compiler, sJitTemp2, sJitTemp1.as(jtPointer));
   }
   else
      compiler->call(sJitTemp1.star(jtPointer, offsetof(ScriptCallable,compiled)),sJitCtx );
}
#endif

struct CallMemberVTable : public CppiaExpr
{
   Expressions args;
   CppiaExpr   *thisExpr;
   int         slot;
   int         scriptVTableOffset;
   bool        isInterfaceCall;
   CppiaFunction *funcProto;
   ExprType    returnType;
   bool        checkInterfaceReturnType;
   bool        boolResult;

   CallMemberVTable(CppiaExpr *inSrc, CppiaExpr *inThis,
                    int inVTableSlot,
                    int inScriptVTableOffset,
                    CppiaFunction *inFuncProto,
             bool inIsInterfaceCall,Expressions &ioArgs)
      : CppiaExpr(inSrc)
   {
      args.swap(ioArgs);
      slot = inVTableSlot;
      thisExpr = inThis;
      isInterfaceCall = inIsInterfaceCall;
      funcProto = inFuncProto;
      returnType = funcProto->cppia.types[funcProto->returnType]->expressionType;
      checkInterfaceReturnType = false;

      scriptVTableOffset = inScriptVTableOffset;
   }
   const char *getName() HXCPP_OVERRIDE { return "CallMemberVTable"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (thisExpr)
         thisExpr = thisExpr->link(inModule);
      LinkExpressions(args,inModule);

      TypeData *type = inModule.types[funcProto->returnType];
      // These types may have natively been returned as ints or non-objects
      checkInterfaceReturnType = isInterfaceCall && (returnType==etFloat || type->isDynamic);

      boolResult = type->haxeClass==ClassOf<bool>();
      return this;
   }
   ExprType getType() HXCPP_OVERRIDE { return returnType; }
   // ScriptCallable **vtable = (ScriptCallable **)thisVal->__GetScriptVTable();

   #define CALL_VTABLE_SETUP(errorValue) \
      hx::Object *thisVal = thisExpr ? thisExpr->runObject(ctx) : ctx->getThis(); \
      BCR_CHECK_RET(errorValue); \
      CPPIA_CHECK(thisVal); \
      ScriptCallable **vtable = (!isInterfaceCall ? (*(ScriptCallable ***)((char *)thisVal +scriptVTableOffset)) : (ScriptCallable **) thisVal->__GetScriptVTable()); \
      unsigned char *pointer = ctx->pointer; \
      ScriptCallable *func = vtable[slot]; \
      func->pushArgs(ctx, thisVal, args); \
      AutoStack save(ctx,pointer); \
      BCR_CHECK_RET(errorValue);

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      CALL_VTABLE_SETUP()
      ctx->runVoid(func);
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      CALL_VTABLE_SETUP(BCRReturn())
      return runContextConvertInt(ctx, checkInterfaceReturnType ? func->getReturnType() : returnType, func);
   }

   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      CALL_VTABLE_SETUP(BCRReturn())
      return runContextConvertFloat(ctx, checkInterfaceReturnType ? func->getReturnType() : returnType, func);
   }
   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      CALL_VTABLE_SETUP(BCRReturn())
      if (boolResult)
         return String(ctx->runInt(func) ? true : false );
      return runContextConvertString(ctx, checkInterfaceReturnType ? func->getReturnType() : returnType, func);
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      CALL_VTABLE_SETUP(BCRReturn())
      if (boolResult)
         return Dynamic(ctx->runInt(func) ? true : false ).mPtr;
      return runContextConvertObject(ctx, checkInterfaceReturnType ? func->getReturnType() : returnType, func);
   }

   bool isBoolInt() HXCPP_OVERRIDE { return boolResult; }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      int framePos = compiler->getCurrentFrameSize();
      if (thisExpr)
      {
         thisExpr->genCode(compiler, JitFramePos(framePos,jtPointer), etObject);
         genNullReferenceExceptionCheck(compiler, JitFramePos(framePos,jtPointer) );
      }
      else
         compiler->move(JitFramePos(framePos,jtPointer), sJitThis);
      compiler->addFrame(etObject);

      for(int i=0;i<funcProto->args.size(); i++)
      {
         ArgInfo &arg = funcProto->args[i];
         ExprType baseType = funcProto->cppia.types[ arg.typeId ]->expressionType;
         ExprType type = arg.optional && baseType!=etString ? etObject : baseType;

         args[i]->genCode( compiler, JitFramePos( compiler->getCurrentFrameSize() ).as( getJitType(type)), type );
         compiler->addFrame(type);
      }

      compiler->restoreFrameSize(framePos);


      JitReg thisVal = thisExpr ? sJitTemp0 : sJitThis;
      if (thisExpr)
         compiler->move( thisVal.as(jtPointer), JitFramePos(framePos,jtPointer) );

      // Store new frame in context ...
      compiler->add( sJitCtxFrame, sJitFrame, JitVal(framePos) );

      TypeData *type = funcProto->cppia.types[funcProto->returnType];
      bool isBoolReturn = type->haxeClass==ClassOf<bool>();

      if (isInterfaceCall)
      {
         //sJitTemp1 = ScriptCallable **vtable = thisVal->__GetScriptVTable();
         compiler->call( (void *)getScriptVTable,thisVal );
         compiler->move( sJitTemp1, sJitReturnReg.as(jtPointer) );
         if (thisExpr)
            compiler->move( thisVal.as(jtPointer), JitFramePos(framePos,jtPointer) );
      }
      else
      {
         //sJitTemp1 = ScriptCallable **vtable = *(ScriptCallable ***)((char *)thisVal +scriptVTableOffset);
         compiler->move(sJitTemp1.as(jtPointer), thisVal.star(jtPointer, scriptVTableOffset) );
      }

      // sJitTemp1 = table[slot]
      compiler->move(sJitTemp1, sJitTemp1.star(jtPointer, slot*sizeof(void *)) );

      // Implementation may return a more general type, with different byte representation
      if (checkInterfaceReturnType)
      {
         JitTemp actualReturnType(compiler,jtInt);
         compiler->move(actualReturnType, sJitTemp1.star(jtInt, offsetof(ScriptCallable,returnType)) );

         // vtable[slot].compiled
         genVTableCall(compiler);
         JumpId isEqual = compiler->compare(cmpI_EQUAL, actualReturnType, (int)returnType);
         // Must be int->Float
         if (returnType==etFloat)
         {
            compiler->move(sJitTemp0.as(jtPointer), sJitCtx.star(jtPointer, offsetof(CppiaCtx,frame)) );
            compiler->convert( sJitTemp0.star(jtInt), etInt, sJitTemp0.star(jtFloat), etFloat );
         }
         else // type -> Dynamic
            compiler->callNative( (void *)fixReturnType, sJitCtx, actualReturnType );

         compiler->comeFrom(isEqual);
      }
      else
      {
         // vtable[slot].compiled
         genVTableCall(compiler);
      }

      genFunctionResult(compiler, inDest, destType, returnType, isBoolReturn);
   }
   #endif
};


enum MemberCallType
{
   callObject,
   callThis,
   callSuperNew,
   callSuper,
};


struct ThisExpr : public CppiaDynamicExpr
{
   ThisExpr(CppiaStream &stream)
   {
   }

   const char *getName() HXCPP_OVERRIDE { return "ThisExpr"; }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { return ctx->getThis(); }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      compiler->convert(sJitThis, etObject, inDest, destType);
   }
   #endif
};


struct ClassOfExpr : public CppiaExprWithValue
{
   int typeId;

   ClassOfExpr(CppiaStream &stream)
   {
      typeId = stream.getTypeId();
   }
   const char *getName() HXCPP_OVERRIDE { return "ClassOfExpr"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      TypeData *type = inModule.types[typeId];
      if (type->cppiaClass)
         value.mPtr = type->cppiaClass->getClass().mPtr;
      else
         value.mPtr = type->haxeClass.mPtr;

      return CppiaExprWithValue::link(inModule);
   }
};


struct CallGlobal : public CppiaExpr
{
   int fieldId;
   Expressions args;

   CallGlobal(CppiaStream &stream)
   {
      fieldId = stream.getStringId();
      int n = stream.getInt();
      ReadExpressions(args,stream,n);
   }

   const char *getName() HXCPP_OVERRIDE { return "CallGlobal"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      String name = inModule.strings[fieldId];

      // A static of an extern host class, such as a property accessor, comes by its C++ name
      int split = name.indexOf(HX_CSTRING("_obj::"), null());
      if (split>0)
      {
         String path = name.substr(0,split);
         if (path.substr(0,2)==HX_CSTRING("::"))
            path = path.substr(2,null());
         hx::Class cls = hx::Class_obj::Resolve(path.split(HX_CSTRING("::"))->join(HX_CSTRING(".")));
         Dynamic func;
         if (cls.mPtr)
            func = cls.mPtr->__Field(name.substr(split+6,null()), HX_PROP_NEVER);
         if (func.mPtr)
         {
            CppiaExpr *replace = new CallDynamicFunction(inModule, this, func, args);
            delete this;
            return replace->link(inModule);
         }
      }

      LinkExpressions(args,inModule);
      return createGlobalBuiltin(this, name, args );
   }
};


#ifdef CPPIA_JIT
static int SLJIT_FUNC getFieldInt( hx::Object *instance, String *name )
{
   TRY_NATIVE
   return instance->__Field(*name, HX_PROP_DYNAMIC);
   CATCH_NATIVE
   return 0;
}

static hx::Object * SLJIT_FUNC getFieldObject( hx::Object *instance, String *name )
{
   TRY_NATIVE
   Dynamic ret =  instance->__Field(*name, HX_PROP_DYNAMIC);
   return ret.mPtr;
   CATCH_NATIVE
   return 0;
}

static void SLJIT_FUNC getFieldFloat( hx::Object *instance, String *name, double *outValue )
{
   TRY_NATIVE
   JitStore(outValue, instance->__Field(*name, HX_PROP_DYNAMIC));
   CATCH_NATIVE
}

static void SLJIT_FUNC getFieldString( hx::Object *instance, String *name, String *outValue )
{
   TRY_NATIVE
   JitStore(outValue, instance->__Field(*name, HX_PROP_DYNAMIC));
   CATCH_NATIVE
}

static int SLJIT_FUNC setFieldInt( hx::Object *instance, String *name, int inValue )
{
   TRY_NATIVE
   instance->__SetField(*name, inValue, HX_PROP_DYNAMIC);
   return inValue;
   CATCH_NATIVE
   return 0;
}
static void SLJIT_FUNC setFieldIntV( hx::Object *instance, String *name, int inValue )
{
   TRY_NATIVE
   instance->__SetField(*name, inValue, HX_PROP_DYNAMIC);
   CATCH_NATIVE
}

// The jit carries Bools as Int; these box the value as a Bool
static int SLJIT_FUNC setFieldBool( hx::Object *instance, String *name, int inValue )
{
   TRY_NATIVE
   instance->__SetField(*name, (bool)inValue, HX_PROP_DYNAMIC);
   return inValue;
   CATCH_NATIVE
   return 0;
}
static void SLJIT_FUNC setFieldBoolV( hx::Object *instance, String *name, int inValue )
{
   TRY_NATIVE
   instance->__SetField(*name, (bool)inValue, HX_PROP_DYNAMIC);
   CATCH_NATIVE
}

static hx::Object * SLJIT_FUNC setFieldObject( hx::Object *instance, String *name, hx::Object *inValue )
{
   TRY_NATIVE
   instance->__SetField(*name, Dynamic(inValue), HX_PROP_DYNAMIC );
   return inValue;
   CATCH_NATIVE
   return 0;
}

static void SLJIT_FUNC setFieldObjectV( hx::Object *instance, String *name, hx::Object *inValue )
{
   TRY_NATIVE
   instance->__SetField(*name, Dynamic(inValue), HX_PROP_DYNAMIC );
   CATCH_NATIVE
}

static void SLJIT_FUNC setFieldFloat( hx::Object *instance, String *name, const double *inValue )
{
   TRY_NATIVE
   instance->__SetField(*name, JitLoad(inValue), HX_PROP_DYNAMIC);
   CATCH_NATIVE
}

static void SLJIT_FUNC setFieldString( hx::Object *instance, String *name, const String *inValue )
{
   TRY_NATIVE
   instance->__SetField(*name, JitLoad(inValue), HX_PROP_DYNAMIC);
   CATCH_NATIVE

}
static void SLJIT_FUNC setFieldVariantV( hx::Object *instance, String *name, cpp::Variant *value )
{
   TRY_NATIVE
   instance->__SetField(*name, JitLoad(value), HX_PROP_DYNAMIC);
   CATCH_NATIVE
}

static cpp::Variant * SLJIT_FUNC setFieldVariant( hx::Object *instance, String *name, cpp::Variant *value )
{
   TRY_NATIVE
   instance->__SetField(*name, JitLoad(value), HX_PROP_DYNAMIC);
   return value;
   CATCH_NATIVE
   return 0;
}


static void SLJIT_FUNC getFieldVariant( hx::Object *instance, String *name, cpp::Variant *outValue )
{
   TRY_NATIVE
   JitStore(outValue, instance->__Field(*name, HX_PROP_DYNAMIC));
   CATCH_NATIVE
}


static void SLJIT_FUNC addVariantObject( cpp::Variant *ioVar, hx::Object *inValue )
{
   TRY_NATIVE
   JitStore(ioVar, Dynamic(JitLoad(ioVar)) + Dynamic(inValue));
   CATCH_NATIVE
}


static void SLJIT_FUNC addVariantInt( cpp::Variant *ioVar, int inValue )
{
   TRY_NATIVE
   // A null counts as 0: it can be held as a null String, which would add its text
   cpp::Variant before = JitLoad(ioVar);
   JitStore(ioVar, before.isNull() ? cpp::Variant(inValue) : before + inValue);
   CATCH_NATIVE
}


static void SLJIT_FUNC addVariantString( cpp::Variant *ioVar, String *inValue )
{
   TRY_NATIVE
   JitStore(ioVar, JitLoad(ioVar) + JitLoad(inValue));
   CATCH_NATIVE
}


static void SLJIT_FUNC addVariantFloat( cpp::Variant *ioVar, double *inValue )
{
   TRY_NATIVE
   cpp::Variant before = JitLoad(ioVar);
   double added = JitLoad(inValue);
   JitStore(ioVar, before.isNull() ? cpp::Variant(added) : before + added);
   CATCH_NATIVE
}

static void SLJIT_FUNC subVariantFloat( cpp::Variant *ioVar, double *inValue )
{
   TRY_NATIVE
   JitStore(ioVar, JitLoad(ioVar) - JitLoad(inValue));
   CATCH_NATIVE
}

static void SLJIT_FUNC divVariantFloat( cpp::Variant *ioVar, double *inValue )
{
   TRY_NATIVE
   JitStore(ioVar, JitLoad(ioVar) / JitLoad(inValue));
   CATCH_NATIVE
}

static void SLJIT_FUNC multVariantFloat( cpp::Variant *ioVar, double *inValue )
{
   TRY_NATIVE
   JitStore(ioVar, JitLoad(ioVar) * JitLoad(inValue));
   CATCH_NATIVE
}

static void SLJIT_FUNC modVariantFloat( cpp::Variant *ioVar, double *inValue )
{
   TRY_NATIVE
   JitStore(ioVar, hx::Mod(JitLoad(ioVar),JitLoad(inValue)));
   CATCH_NATIVE
}

static void SLJIT_FUNC andVariantInt( cpp::Variant *ioVar, int inValue )
{
   TRY_NATIVE
   JitStore(ioVar, (int)(JitLoad(ioVar)) & inValue);
   CATCH_NATIVE
}


static void SLJIT_FUNC orVariantInt( cpp::Variant *ioVar, int inValue )
{
   TRY_NATIVE
   JitStore(ioVar, (int)(JitLoad(ioVar)) | inValue);
   CATCH_NATIVE
}

static void SLJIT_FUNC xorVariantInt( cpp::Variant *ioVar, int inValue )
{
   TRY_NATIVE
   JitStore(ioVar, (int)(JitLoad(ioVar)) ^ inValue);
   CATCH_NATIVE
}

static void SLJIT_FUNC shlVariantInt( cpp::Variant *ioVar, int inValue )
{
   TRY_NATIVE
   JitStore(ioVar, (int)(JitLoad(ioVar)) << inValue);
   CATCH_NATIVE
}

static void SLJIT_FUNC shrVariantInt( cpp::Variant *ioVar, int inValue )
{
   TRY_NATIVE
   JitStore(ioVar, (int)(JitLoad(ioVar)) >> inValue);
   CATCH_NATIVE
}

static void SLJIT_FUNC ushrVariantInt( cpp::Variant *ioVar, int inValue )
{
   TRY_NATIVE
   JitStore(ioVar, (unsigned int)(int)(JitLoad(ioVar)) >> inValue);
   CATCH_NATIVE
}


static void SLJIT_FUNC incByNameV( hx::Object *inObj, String *inName )
{
   TRY_NATIVE
   inObj->__SetField( *inName, inObj->__Field(*inName, HX_PROP_DYNAMIC) + 1, HX_PROP_DYNAMIC);
   CATCH_NATIVE
}

static void SLJIT_FUNC decByNameV( hx::Object *inObj, String *inName )
{
   TRY_NATIVE
   inObj->__SetField( *inName, inObj->__Field(*inName, HX_PROP_DYNAMIC) - 1, HX_PROP_DYNAMIC);
   CATCH_NATIVE
}


static cpp::Variant * SLJIT_FUNC preIncByName( hx::Object *inObj, String *inName, cpp::Variant *ioBuf )
{
   TRY_NATIVE
   JitStore(ioBuf, inObj->__Field(*inName, HX_PROP_DYNAMIC) + 1);
   inObj->__SetField( *inName, JitLoad(ioBuf), HX_PROP_DYNAMIC);
   return ioBuf;
   CATCH_NATIVE
   return 0;
}


static cpp::Variant * SLJIT_FUNC postIncByName( hx::Object *inObj, String *inName, cpp::Variant *ioBuf )
{
   TRY_NATIVE
   JitStore(ioBuf, inObj->__Field(*inName, HX_PROP_DYNAMIC));
   inObj->__SetField( *inName, JitLoad(ioBuf) + 1, HX_PROP_DYNAMIC);
   return ioBuf;
   CATCH_NATIVE
   return 0;
}


static cpp::Variant * SLJIT_FUNC postDecByName( hx::Object *inObj, String *inName, cpp::Variant *ioBuf )
{
   TRY_NATIVE
   JitStore(ioBuf, inObj->__Field(*inName, HX_PROP_DYNAMIC));
   inObj->__SetField( *inName, JitLoad(ioBuf) - 1, HX_PROP_DYNAMIC);
   return ioBuf;
   CATCH_NATIVE
   return 0;
}


static cpp::Variant * SLJIT_FUNC preDecByName( hx::Object *inObj, String *inName, cpp::Variant *ioBuf )
{
   TRY_NATIVE
   JitStore(ioBuf, inObj->__Field(*inName, HX_PROP_DYNAMIC) - 1);
   inObj->__SetField( *inName, JitLoad(ioBuf), HX_PROP_DYNAMIC);
   return ioBuf;
   CATCH_NATIVE
   return 0;
}




#endif



struct FieldByName : public CppiaDynamicExpr
{
   CppiaExpr   *object;
   String      name;
   CppiaExpr   *value;
   AssignOp    assign;
   CrementOp   crement;
   hx::Class   staticClass;


   FieldByName(CppiaExpr *inSrc, CppiaExpr *inObject, hx::Class inStaticClass,
               String inName, AssignOp inAssign, CrementOp inCrement, CppiaExpr *inValue)
      : CppiaDynamicExpr(inSrc)
   {
      object = inObject;
      staticClass = inStaticClass;
      name = inName;
      assign = inAssign;
      crement = inCrement;
      value = inValue;
   }

   const char *getName() HXCPP_OVERRIDE { return "FieldByName"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (value)
         value = value->link(inModule);
      if (object)
         object = object->link(inModule);
      inModule.markable.push_back(this);
      return this;
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *obj = object ? object->runObject(ctx) : staticClass.mPtr ? staticClass.mPtr : ctx->getThis(false);
      BCR_CHECK;
      CPPIA_CHECK(obj);

      if (crement==coNone && assign==aoNone)
         return Dynamic(obj->__Field(name,HX_PROP_DYNAMIC)).mPtr;

      if (crement!=coNone)
      {
         Dynamic val0 = obj->__Field(name,HX_PROP_DYNAMIC);
         BCR_CHECK;
         Dynamic val1 = val0 + (crement<=coPostInc ? 1 : -1);
         obj->__SetField(name, val1,HX_PROP_DYNAMIC);
         BCR_CHECK;
         return crement & coPostInc ? val0.mPtr : val1.mPtr;
      }
      if (assign == aoSet)
      {
         hx::Object *val = value->runObject(ctx);
         BCR_CHECK;
         return Dynamic(obj->__SetField(name,val,HX_PROP_DYNAMIC)).mPtr;
      }

      Dynamic val0 = obj->__Field(name,HX_PROP_DYNAMIC);
      BCR_CHECK;
      Dynamic val1;

      switch(assign)
      {
         case aoAdd: val1 = addDynamics(val0, value->runObject(ctx), isKnownNumber(value)); break;
         case aoMult: val1 = val0 * value->runFloat(ctx); break;
         case aoDiv: val1 = val0 / value->runFloat(ctx); break;
         case aoSub: val1 = val0 - value->runFloat(ctx); break;
         case aoAnd: val1 = (int)val0 & value->runInt(ctx); break;
         case aoOr: val1 = (int)val0 | value->runInt(ctx); break;
         case aoXOr: val1 = (int)val0 ^ value->runInt(ctx); break;
         case aoShl: val1 = (int)val0 << value->runInt(ctx); break;
         case aoShr: val1 = (int)val0 >> value->runInt(ctx); break;
         case aoUShr: val1 = hx::UShr((int)val0,value->runInt(ctx)); break;
         case aoMod: val1 = hx::Mod(val0 ,value->runFloat(ctx)); break;
         default: ;
      }
      BCR_CHECK;
      obj->__SetField(name,val1,HX_PROP_DYNAMIC);
      return val1.mPtr;
   }

   #ifdef CPPIA_JIT
   static int SLJIT_FUNC getInt( hx::Object *inSrc, String *inName )
   {
      return inSrc->__Field(*inName,HX_PROP_DYNAMIC);
   }
   static hx::Object * SLJIT_FUNC getObject( hx::Object *inSrc, String *inName )
   {
      return Dynamic(inSrc->__Field(*inName,HX_PROP_DYNAMIC)).mPtr;
   }


   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      if (crement==coNone && assign==aoNone)
      {
         CPPIALOG("FieldAccess without set\n");
         return;
      }


      JitTemp objTemp(compiler, jtPointer);
      JitVal  objSrc;

      if (object)
      {
         object->genCode(compiler, objTemp, etObject);
         genNullReferenceExceptionCheck(compiler, objTemp);
         objSrc = objTemp;
      }
      else if (staticClass.mPtr)
      {
         objSrc = JitVal( (void *)staticClass.mPtr );
      }
      else
      {
         objSrc = sJitThis;
      }


      bool ret = destType==etInt || destType==etString || destType==etObject || destType==etFloat;
      if (crement!=coNone)
      {
         if (!ret)
         {
            if (crement==coPostInc || crement==coPreInc)
               compiler->callNative((void *)incByNameV, objSrc, (void *)&name );
            else
               compiler->callNative((void *)decByNameV, objSrc, (void *)&name );
            compiler->checkException();
         }
         else
         {
            JitTemp gotVal(compiler, etString, sizeof(cpp::Variant));
            void *func = 0;
            switch(crement)
            {
               case coPostInc: func = (void *)postIncByName; break;
               case coPreInc: func = (void *)preIncByName; break;
               case coPostDec: func = (void *)postDecByName; break;
               case coPreDec: func = (void *)preDecByName; break;
               default:
                  CPPIALOG("Error in crement?\n");
                  CppiaTrap();
            }
            compiler->callNative(func, objSrc, (void *)&name, gotVal );
            compiler->checkException();
            compiler->genVariantValueTemp0(0, inDest, destType);
         }

         return;
      }

      if (assign == aoSet)
      {
         switch(value->getType())
         {
            case etObject:
               value->genCode(compiler,sJitArg2.as(jtPointer), etObject);
               compiler->callNative( ret ? (void *)setFieldObject : (void *)setFieldObjectV, objSrc, (void *)&name, sJitArg2.as(jtPointer) );
               compiler->checkException();
               if (ret)
                  compiler->convertReturnReg(etObject, inDest, destType );
               break;
            case etInt:
               {
               bool isBool = value->isBoolInt();
               value->genCode(compiler,sJitArg2.as(jtInt), etInt);
               void *func = isBool ? (ret ? (void *)setFieldBool : (void *)setFieldBoolV) :
                                     (ret ? (void *)setFieldInt : (void *)setFieldIntV);
               compiler->callNative( func, objSrc, (void *)&name, sJitArg2.as(jtInt) );
               compiler->checkException();
               if (ret)
                  compiler->convertReturnReg(etInt, inDest, destType, isBool );
               }
               break;
            case etString:
               {
               JitTemp temp(compiler, jtString);
               value->genCode(compiler,temp, etString);
               compiler->callNative( (void *)setFieldString, objSrc, (void *)&name, temp );
               compiler->checkException();
               if (ret)
                  compiler->convert(temp, etString, inDest, destType );
               }
               break;
            case etFloat:
               {
               JitTemp temp(compiler, jtFloat);
               value->genCode(compiler,temp, etFloat);
               compiler->callNative( (void *)setFieldFloat, objSrc, (void *)&name, temp );
               compiler->checkException();
               if (ret)
                  compiler->convert(temp, etFloat, inDest, destType );
               }
               break;
            default:
               CPPIALOG("Unknown set type %d\n", destType);
               CppiaTrap();
         }
      }
      else
      {
         JitTemp gotVal(compiler, etString, sizeof(cpp::Variant));
         compiler->callNative( (void *)getFieldVariant, objSrc, (void *)&name, gotVal );
         compiler->checkException();

         if (assign==aoAdd)
         {
            switch(value->getType())
            {
               case etObject:
                  value->genCode(compiler,sJitArg1.as(jtPointer), etObject);
                  compiler->callNative( (void *)addVariantObject, gotVal, sJitArg1.as(jtPointer) );
                  compiler->checkException();
                  break;
               case etInt:
                  // A Bool adds its word to a String, not 1 or 0
                  if (value->isBoolInt())
                  {
                     value->genCode(compiler,sJitArg1.as(jtPointer), etObject);
                     compiler->callNative( (void *)addVariantObject, gotVal, sJitArg1.as(jtPointer) );
                     compiler->checkException();
                     break;
                  }
                  value->genCode(compiler,sJitArg1.as(jtInt), etInt);
                  compiler->callNative( (void *)addVariantInt, gotVal, sJitArg1.as(jtPointer) );
                  compiler->checkException();
                  break;
               case etString:
                  {
                  JitTemp sval(compiler, etString);
                  value->genCode(compiler,sval, etString);
                  compiler->callNative( (void *)addVariantString, gotVal, sval);
                  compiler->checkException();
                  }
                  break;
               case etFloat:
                  {
                  JitTemp fval(compiler, jtFloat);
                  value->genCode(compiler,fval, etFloat);
                  compiler->callNative( (void *)addVariantFloat, gotVal, fval);
                  compiler->checkException();
                  }
                  break;
               default:
                  CPPIALOG("Unknown add type %d\n", destType);
                  CppiaTrap();
             }
         }
         else if (assign==aoMult || assign==aoDiv || assign==aoMod || assign==aoSub)
         {
            JitTemp fval(compiler,jtFloat);
            value->genCode(compiler, fval, etFloat);
            switch(assign)
            {
               case aoMult: compiler->callNative( (void *)multVariantFloat, gotVal, fval); compiler->checkException(); break;
               case aoDiv: compiler->callNative( (void *)divVariantFloat, gotVal, fval); compiler->checkException(); break;
               case aoMod: compiler->callNative( (void *)modVariantFloat, gotVal, fval); compiler->checkException(); break;
               case aoSub: compiler->callNative( (void *)subVariantFloat, gotVal, fval); compiler->checkException(); break;
               default: ;
            }
         }
         else
         {
            value->genCode(compiler, sJitTemp2, etInt);
            switch(assign)
            {
               case aoAnd: compiler->callNative( (void *)andVariantInt, gotVal, sJitTemp2.as(jtInt)); compiler->checkException(); break;
               case aoOr: compiler->callNative( (void *)orVariantInt, gotVal, sJitTemp2.as(jtInt)); compiler->checkException(); break;
               case aoXOr: compiler->callNative( (void *)xorVariantInt, gotVal, sJitTemp2.as(jtInt)); compiler->checkException(); break;
               case aoShl: compiler->callNative( (void *)shlVariantInt, gotVal, sJitTemp2.as(jtInt)); compiler->checkException(); break;
               case aoShr: compiler->callNative( (void *)shrVariantInt, gotVal, sJitTemp2.as(jtInt)); compiler->checkException(); break;
               case aoUShr: compiler->callNative( (void *)ushrVariantInt, gotVal, sJitTemp2.as(jtInt)); compiler->checkException(); break;
               default: ;
            }
         }

         if (ret)
         {
            compiler->callNative( (void *)setFieldVariant, objSrc, (void *)&name, gotVal );
            compiler->checkException();
            compiler->genVariantValueTemp0(0, inDest, destType);
         }
         else
            compiler->callNative( (void *)setFieldVariantV, objSrc, (void *)&name, gotVal );
            compiler->checkException();
      }
   }
   #endif
};


// A host's static that holds an object. Defined after HostObjectReference
CppiaExpr *createHostStaticAccess(CppiaExpr *inSrc, hx::Class inClass, String inName, hx::Object **inPtr);

struct GetFieldByName : public CppiaDynamicExpr
{
   int         nameId;
   int         classId;
   int         vtableSlot;
   CppiaExpr   *object;
   String      name;
   bool        isInterface;
   bool        isStatic;
   hx::Class       staticClass;

   GetFieldByName(CppiaStream &stream,bool isThisObject,bool inIsStatic=false)
   {
      classId = stream.getTypeId();
      nameId = stream.getStringId();
      isStatic = inIsStatic;
      object = (isThisObject||isStatic) ? 0 : createCppiaExpr(stream);
      name.raw_ref() = 0;
      isInterface = false;
      vtableSlot = -1;
   }
   GetFieldByName(const CppiaExpr *inSrc, int inNameId, CppiaExpr *inObject,bool inIsStatic)
      : CppiaDynamicExpr(inSrc)
   {
      classId = 0;
      nameId = inNameId;
      object = inObject;
      isStatic = inIsStatic;
      isInterface = false;
      name.raw_ref() = 0;
      vtableSlot = -1;
   }
   const char *getName() HXCPP_OVERRIDE { return "GetFieldByName"; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (object)
         object = object->link(inModule);
      TypeData *type = inModule.types[classId];
      if (!isStatic && type->cppiaClass)
      {
         vtableSlot  = type->cppiaClass->findFunctionSlot(nameId);
         isInterface = type->cppiaClass->isInterface;
         name = inModule.strings[nameId];
      }
      else if (isStatic)
      {
         if (type->cppiaClass)
         {
            CppiaVar *var = type->cppiaClass->findVar(true,nameId);
            if (var)
            {
               CppiaExpr *replace = var->createAccess(this);
               if (!replace)
                  throw "Bad replace";
               replace->link(inModule);
               delete this;
               return replace;
            }

            CppiaExpr *func = type->cppiaClass->findFunction(true,nameId);
            if (func)
            {
               CppiaExprWithValue *replace = new CppiaExprWithValue(this);
               replace->link(inModule);
               replace->value = createMemberClosure(0, ((ScriptCallable *)func));
               delete this;
               return replace;
            }
         }

         staticClass = type->haxeClass;
         if (!staticClass.mPtr)
         {
            inModule.linkMiss(this, std::string("static ") + type->name.c_str() + "." + inModule.strings[nameId].c_str());
            return new LinkMissExpr(this);
         }
         name = inModule.strings[nameId];
         if (hostLacksField(staticClass, name, true))
         {
            inModule.linkMiss(this, std::string("static ") + type->name.c_str() + "." + name.c_str());
            return new LinkMissExpr(this);
         }
         const StaticInfo *info = staticClass->GetStaticStorage(name);
         bool direct = info && info->type!=hx::fsUnknown;

         // A host static can hold a typed function at API level 500, which a
         // script closure must be converted to on the way in: stored through
         // an hx::Object pointer, it is not callable as one
         // (HaxeFoundation/hxcpp#1365). Below that an object static holds the
         // object as it is, as an object field does, and statics are roots,
         // so a store needs no barrier
         #if (HXCPP_API_LEVEL>=500)
         if (direct && info->type==fsObject)
            direct = false;
         #endif

         if (direct)
         {
             CppiaExpr* replace = info->type==fsObject ? createHostStaticAccess(this, staticClass, name, (hx::Object **)info->address) :
                                                         createStaticAccess(this, info->type, info->address);
             replace->link(inModule);
             delete this;
             return replace;
         }
      }

      // Use runtime lookup...
      if (vtableSlot==-1 || staticClass.mPtr)
      {
         name = inModule.strings[nameId];
         inModule.markable.push_back(this);
      }
      return this;
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *instance = object ? object->runObject(ctx) : isStatic ? staticClass.mPtr : ctx->getThis(false);
      BCR_CHECK;
      CPPIA_CHECK(instance);
      if (vtableSlot!=-1)
      {
         //if (isInterface)
         //   instance = instance->__GetRealObject();

         ScriptCallable **vtable = (ScriptCallable **)instance->__GetScriptVTable();
         ScriptCallable *func = vtable[vtableSlot];
         if (func==0)
         {
            CPPIALOG("Could not find vtable entry %s intf=%d (%d)\n", name.out_str(), isInterface, vtableSlot);
            return 0;
         }

         return createMemberClosure(instance, func);
      }

      return Dynamic(instance->__Field(name,HX_PROP_DYNAMIC)).mPtr;
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      // TODO - interfaces
      if (object)
      {
         object->genCode(compiler, sJitTemp0.as(jtPointer), etObject);
         genNullReferenceExceptionCheck(compiler, sJitTemp0);
      }
      else if (isStatic)
      {
         compiler->move(sJitTemp0, (void *)&staticClass.mPtr);
         compiler->move(sJitTemp0, sJitTemp0.star() );
      }
      else
      {
         // this...
         compiler->move(sJitTemp0, sJitThis );
      }

      switch(destType)
      {
         case etInt:
            compiler->callNative( (void *)getFieldInt, sJitTemp0.as(jtPointer), (void *)&name);
            compiler->checkException();
            compiler->move(inDest.as(jtInt), sJitReturnReg.as(jtInt));
            break;
         case etFloat:
            if (isMemoryVal(inDest))
            {
               compiler->callNative( (void *)getFieldFloat, sJitTemp0.as(jtPointer),  (void *)&name, inDest.as(jtFloat) );
               compiler->checkException();
            }
            else
            {
               JitTemp floatResult(compiler, jtFloat);
               compiler->callNative( (void *)getFieldFloat, sJitTemp0.as(jtPointer), &name, floatResult );
               compiler->checkException();
               compiler->move(inDest.as(jtFloat), floatResult);
            }
            break;
         case etString:
            compiler->callNative( (void *)getFieldString, sJitTemp0.as(jtPointer),  (void *)&name, inDest.as(jtString) );
            compiler->checkException();
            break;
         case etObject:
            compiler->callNative( (void *)getFieldObject, sJitTemp0.as(jtPointer), (void *)&name);
            compiler->checkException();
            compiler->move(inDest.as(jtPointer), sJitReturnReg.as(jtPointer));
            break;
         default: ;
      }
   }
   #endif

   CppiaExpr   *makeSetter(AssignOp inOp,CppiaExpr *inValue) HXCPP_OVERRIDE
   {
      // delete this - remove markable?
      return new FieldByName(this, object, staticClass, name, inOp, coNone, inValue);
   }

   CppiaExpr   *makeCrement(CrementOp inOp) HXCPP_OVERRIDE
   {
      // delete this - remove markable?
      return new FieldByName(this, object, staticClass, name, aoNone, inOp, 0);
   }

};



// How a call has an argument, so it can pass it to a script closure that takes that
//  type without boxing it. A Bool goes as an Int but boxes as a Bool
enum CallArgKind { cakObject, cakInt, cakBool, cakFloat, cakString };

static inline ExprType callArgType(unsigned char inKind)
{
   switch(inKind)
   {
      case cakInt:
      case cakBool: return etInt;
      case cakFloat: return etFloat;
      case cakString: return etString;
      default: return etObject;
   }
}

// The bytes an argument of the kind takes in a frame
static inline int callArgSize(unsigned char inKind)
{
   switch(inKind)
   {
      case cakInt:
      case cakBool: return sizeof(int);
      case cakFloat: return sizeof(Float);
      case cakString: return sizeof(String);
      default: return sizeof(hx::Object *);
   }
}

// Puts back ctx's pointer and frame as they were when it was made. Unlike AutoStack,
//  it starts no frame, so the arguments still run in the caller's
struct RestoreStack
{
   CppiaCtx *ctx;
   unsigned char *pointer;
   unsigned char *frame;

   RestoreStack(CppiaCtx *inCtx) : ctx(inCtx), pointer(inCtx->pointer), frame(inCtx->frame) { }
   ~RestoreStack()
   {
      ctx->pointer = pointer;
      ctx->frame = frame;
   }
};

struct Call : public CppiaDynamicExpr
{
   Expressions args;
   CppiaExpr   *func;
   // Each argument's CallArgKind
   std::vector<unsigned char> argKinds;
   // The arguments' types as a script function's signature has them
   std::string argSignature;
   // The type id the module's __cppia_call_types gives the result, or -1. Haxe writes a
   //  CALL with no result type, so without one the result is a Dynamic
   int resultTypeId;
   // What the result is to the expressions around the call: etObject, or with a type,
   //  etInt (a Bool too), etFloat or etString
   ExprType resultType;
   bool resultBool;
   // The function of every closure the call can be given, when it calls through a
   //  local declared with a function literal that nothing writes again: the
   //  literal's. Set by resolveLocalCalls once the module is linked
   ScriptCallable *knownTarget;

   Call(CppiaStream &stream) : resultTypeId(-1), resultType(etObject), resultBool(false), knownTarget(0)
   {
      // Counted before the expressions inside it, as the CALLs were written
      stream.module->closureCalls.push_back(this);
      int argCount = stream.getInt();
      func = createCppiaExpr(stream);
      ReadExpressions(args,stream,argCount);
   }

   Call( CppiaExpr *inSrc, int inNameId, CppiaExpr *inObject, Expressions &inArgs ) :
        CppiaDynamicExpr(inSrc), resultTypeId(-1), resultType(etObject), resultBool(false), knownTarget(0)
   {
      std::swap(args, inArgs);

      func = new GetFieldByName(this, inNameId, inObject, false);
   }


   const char *getName() HXCPP_OVERRIDE { return "Call"; }
   ExprType getType() HXCPP_OVERRIDE { return resultType; }
   bool isBoolInt() HXCPP_OVERRIDE { return resultBool; }

   // A Bool result is 0 or 1 whatever an unsafe cast gave, as a C++ bool from a Dynamic is
   inline int typedInt(int inValue) { return resultBool ? inValue!=0 : inValue; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      // Types link before expressions, so the type's own expression type is known.
      //  Only Int, Bool, Float and String change how the call is used
      if (resultTypeId>=0)
      {
         TypeData *type = inModule.types[resultTypeId];
         switch(type->expressionType)
         {
            case etInt:
               resultType = etInt;
               resultBool = type->haxeClass==ClassOf<bool>();
               break;
            case etFloat:
            case etString:
               resultType = type->expressionType;
               break;
            default: ;
         }
      }
      if (CppiaStackVar *local = readLocal(func, inModule))
      {
         CppiaModule::LocalCall call = { local, &knownTarget };
         inModule.localCalls.push_back(call);
      }
      func = func->link(inModule);
      LinkExpressions(args,inModule);
      argKinds.resize(args.size());
      for(int a=0;a<args.size();a++)
      {
         switch(args[a]->getType())
         {
            case etInt: argKinds[a] = args[a]->isBoolInt() ? cakBool : cakInt; break;
            case etFloat: argKinds[a] = cakFloat; break;
            case etString: argKinds[a] = cakString; break;
            default: argKinds[a] = cakObject;
         }
      }
      argSignature = "(";
      for(int a=0;a<args.size();a++)
         switch(argKinds[a])
         {
            case cakInt: case cakBool: argSignature += 'i'; break;
            case cakFloat: argSignature += 'f'; break;
            case cakString: argSignature += 's'; break;
            default: argSignature += 'o';
         }
      argSignature += ")";
      return this;
   }

   // The function of a script closure that takes each argument as the type the call has
   //  it in, so the call can put them in its frame as they are; 0 when they must be boxed.
   //  A closure given more arguments than it takes, which ignores the rest, has them boxed
   ScriptCallable *directTarget(hx::Object *inFunction)
   {
      ScriptCallable *target = scriptClosureTarget(inFunction);
      if (!target)
         return 0;
      int n = args.size();
      if (n > (int)target->args.size())
         return 0;
      for(int a=0;a<n;a++)
         if (target->args[a].argType!=callArgType(argKinds[a]))
            return 0;
      return target;
   }

   // The array type a closure's argument wants an object converted to, as __run converts it
   static inline ArrayType wantedArray(ScriptCallable *inTarget, int inArg)
   {
      TypeData *type = inTarget->args[inArg].type;
      return type ? type->arrayType : arrNotArray;
   }

   // Pushes a slot for this and the arguments as they are, then runs the closure in that
   //  frame, leaving its result at ctx->frame. False if an argument breaks, continues,
   //  returns or throws, and nothing ran
   bool runDirect(CppiaCtx *ctx, hx::Object *inFunction, ScriptCallable *inTarget)
   {
      unsigned char *frame = ctx->pointer;
      ctx->push( (hx::Object *)0 );
      for(int a=0;a<args.size();a++)
      {
         switch(argKinds[a])
         {
            case cakInt:
            case cakBool:
               ctx->pushInt(args[a]->runInt(ctx));
               break;
            case cakFloat:
               ctx->pushFloat(args[a]->runFloat(ctx));
               break;
            case cakString:
               ctx->pushString(args[a]->runString(ctx));
               break;
            default:
               {
                  hx::Object *value = args[a]->runObject(ctx);
                  ArrayType want = wantedArray(inTarget, a);
                  if (value && want!=arrNotArray)
                     value = DynamicToArrayType(value, want);
                  ctx->pushObject(value);
               }
         }
         BCR_CHECK_RET(false);
      }
      ctx->frame = frame;
      runScriptClosure(ctx, inFunction, args.size(), true);
      return true;
   }

   // Calls inFunction through __run, with each argument boxed
   hx::Object *runBoxed(CppiaCtx *ctx, hx::Object *funcVal)
   {
      int size = args.size();
#if (HXCPP_API_LEVEL>=500)
      Array<Dynamic> argArray = Array_obj<Dynamic>::__new(size, size);
      for (int s = 0; s < size; s++)
      {
          argArray->__unsafe_set(s, Dynamic(args[s]->runObject(ctx)));
          BCR_CHECK;
      }

      return funcVal->__Run(argArray).mPtr;
#else
      switch(size)
      {
         case 0:
           return funcVal->__run().mPtr;

         case 1:
           {
           Dynamic a0 =  args[0]->runObject(ctx);
           BCR_CHECK;
           return funcVal->__run(a0).mPtr;
           }

         case 2:
           {
           Dynamic a0 = args[0]->runObject(ctx);
           BCR_CHECK;
           Dynamic a1 = args[1]->runObject(ctx);
           BCR_CHECK;
           return funcVal->__run(a0,a1).mPtr;
           }
         case 3:
           {
           Dynamic a0 = args[0]->runObject(ctx);
           BCR_CHECK;
           Dynamic a1 = args[1]->runObject(ctx);
           BCR_CHECK;
           Dynamic a2 = args[2]->runObject(ctx);
           BCR_CHECK;
           return funcVal->__run(a0,a1,a2).mPtr;
           }
         case 4:
           {
           Dynamic a0 = args[0]->runObject(ctx);
           BCR_CHECK;
           Dynamic a1 = args[1]->runObject(ctx);
           BCR_CHECK;
           Dynamic a2 = args[2]->runObject(ctx);
           BCR_CHECK;
           Dynamic a3 = args[3]->runObject(ctx);
           BCR_CHECK;
           return funcVal->__run(a0,a1,a2,a3).mPtr;
           }
         case 5:
           {
           Dynamic a0 = args[0]->runObject(ctx);
           BCR_CHECK;
           Dynamic a1 = args[1]->runObject(ctx);
           BCR_CHECK;
           Dynamic a2 = args[2]->runObject(ctx);
           BCR_CHECK;
           Dynamic a3 = args[3]->runObject(ctx);
           BCR_CHECK;
           Dynamic a4 = args[4]->runObject(ctx);
           BCR_CHECK;
           return funcVal->__run(a0,a1,a2,a3,a4).mPtr;
           }


         default:
            Array<Dynamic> argArray = Array_obj<Dynamic>::__new(size,size);
            for(int s=0;s<size;s++)
            {
               argArray->__unsafe_set(s, Dynamic(args[s]->runObject(ctx)));
               BCR_CHECK;
            }

            return funcVal->__Run(argArray).mPtr;
      }
#endif
      return 0;
   }

   // Each run below calls a script closure that takes the arguments as they are with
   //  them unboxed, and reads its result as it is when it has the type wanted. Anything
   //  else goes through runBoxed and converts the result as it always has
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *funcVal = func->runObject(ctx);
      BCR_CHECK;
      CPPIA_CHECK_FUNC(funcVal);
      ScriptCallable *target = directTarget(funcVal);
      if (!target)
         return runBoxed(ctx, funcVal);
      RestoreStack restore(ctx);
      if (!runDirect(ctx, funcVal, target))
         return 0;
      return target->returnType==etObject ? ctx->getObjectPtr() : boxScriptClosureResult(ctx, target);
   }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *funcVal = func->runObject(ctx);
      BCR_CHECK;
      CPPIA_CHECK_FUNC(funcVal);
      ScriptCallable *target = directTarget(funcVal);
      if (!target)
         return typedInt(ValToInt(runBoxed(ctx, funcVal)));
      RestoreStack restore(ctx);
      if (!runDirect(ctx, funcVal, target))
         return 0;
      return typedInt(target->returnType==etInt ? ctx->getInt() : ValToInt(boxScriptClosureResult(ctx, target)));
   }

   // A call with a type gives its result as that type before anything else is made of
   //  it: an Int call where a Float or a String is wanted gives its Int as one, as
   //  generated C++ converts a Dynamic to an int first. Where an object is wanted it
   //  is the closure's own result, as a Dynamic it is assigned to in C++ is
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (resultType==etInt)
         return runInt(ctx);
      hx::Object *funcVal = func->runObject(ctx);
      BCR_CHECK;
      CPPIA_CHECK_FUNC(funcVal);
      ScriptCallable *target = directTarget(funcVal);
      if (!target)
         return ValToFloat(runBoxed(ctx, funcVal));
      RestoreStack restore(ctx);
      if (!runDirect(ctx, funcVal, target))
         return 0;
      // An Int, as an Int call used with a Float has it, is the Float its box would give
      if (target->returnType==etInt)
         return ctx->getInt();
      return target->returnType==etFloat ? ctx->getFloat() : ValToFloat(boxScriptClosureResult(ctx, target));
   }

   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (resultType==etInt)
      {
         int value = runInt(ctx);
         BCR_CHECK;
         return resultBool ? String((bool)value) : String(value);
      }
      if (resultType==etFloat)
      {
         Float value = runFloat(ctx);
         BCR_CHECK;
         return String(value);
      }
      hx::Object *funcVal = func->runObject(ctx);
      BCR_CHECK;
      CPPIA_CHECK_FUNC(funcVal);
      ScriptCallable *target = directTarget(funcVal);
      hx::Object *result = 0;
      if (!target)
      {
         result = runBoxed(ctx, funcVal);
         BCR_CHECK;
      }
      else
      {
         RestoreStack restore(ctx);
         if (!runDirect(ctx, funcVal, target))
            return String();
         if (target->returnType==etString)
            return ctx->getString();
         result = boxScriptClosureResult(ctx, target);
      }
      return result ? result->toString() : String();
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *funcVal = func->runObject(ctx);
      BCR_VCHECK;
      CPPIA_CHECK_FUNC(funcVal);
      ScriptCallable *target = directTarget(funcVal);
      if (!target)
      {
         runBoxed(ctx, funcVal);
         return;
      }
      RestoreStack restore(ctx);
      runDirect(ctx, funcVal, target);
   }

   #ifdef CPPIA_JIT
   // The result of a call from jitted code, stored at inSlot as inType
   static void storeResult(unsigned char *inSlot, ExprType inType, hx::Object *inValue)
   {
      switch(inType)
      {
         case etInt: CppiaCtx::setSlot(inSlot, inValue ? inValue->__ToInt() : 0); break;
         case etFloat: CppiaCtx::setSlot(inSlot, inValue ? inValue->__ToDouble() : 0.0); break;
         case etString: CppiaCtx::setSlot(inSlot, inValue ? inValue->toString() : String()); break;
         case etObject: CppiaCtx::setSlot(inSlot, inValue); break;
         default: ;
      }
   }

   // Boxes the arguments jitted code left after the this slot at inBase, each as its
   //  kind, and calls inFunction through __run, as callDynamic does
   hx::Object *runJitBoxed(CppiaCtx *ctx, hx::Object *inFunction, unsigned char *inBase)
   {
      int n = args.size();
      unsigned char *slot = inBase + sizeof(hx::Object *);
      #define CALL_BOX_ARG(target) \
         switch(argKinds[a]) \
         { \
            case cakInt: target = CppiaCtx::getSlot<int>(slot); break; \
            case cakBool: target = CppiaCtx::getSlot<int>(slot)!=0; break; \
            case cakFloat: target = CppiaCtx::getSlot<Float>(slot); break; \
            case cakString: target = CppiaCtx::getSlot<String>(slot); break; \
            default: target = CppiaCtx::getSlot<hx::Object *>(slot); \
         } \
         slot += callArgSize(argKinds[a]);

      // Each is copied out before the call, whose frame starts at inBase over them
#if (HXCPP_API_LEVEL<500)
      if (n<=5)
      {
         Dynamic boxed[5];
         for(int a=0;a<n;a++)
         {
            CALL_BOX_ARG(boxed[a])
         }
         ctx->pointer = inBase;
         switch(n)
         {
            case 0: return inFunction->__run().mPtr;
            case 1: return inFunction->__run(boxed[0]).mPtr;
            case 2: return inFunction->__run(boxed[0],boxed[1]).mPtr;
            case 3: return inFunction->__run(boxed[0],boxed[1],boxed[2]).mPtr;
            case 4: return inFunction->__run(boxed[0],boxed[1],boxed[2],boxed[3]).mPtr;
            default: return inFunction->__run(boxed[0],boxed[1],boxed[2],boxed[3],boxed[4]).mPtr;
         }
      }
#endif
      Array<Dynamic> argArray = Array_obj<Dynamic>::__new(n,n);
      for(int a=0;a<n;a++)
      {
         Dynamic value;
         CALL_BOX_ARG(value)
         argArray[a] = value;
      }
      #undef CALL_BOX_ARG
      ctx->pointer = inBase;
      return inFunction->__Run(argArray).mPtr;
   }

   // Called by jitted code with ctx->frame at a slot for this and the arguments after
   //  it, each as its kind. Leaves the result in that slot as RESULT
   template<int RESULT>
   static void SLJIT_FUNC runJit(CppiaCtx *ctx, hx::Object *inFunction, Call *inCall)
   {
      if (!inFunction)
      {
         ctx->exception = Dynamic(HX_CSTRING("Null Function")).mPtr;
         __hx_stack_set_last_exception();
         return;
      }
      unsigned char *base = ctx->frame;
      unsigned char *oldPointer = ctx->pointer;
      TRY_NATIVE
         ScriptCallable *target = inCall->directTarget(inFunction);
         if (target)
         {
            unsigned char *slot = base + sizeof(hx::Object *);
            for(int a=0;a<inCall->args.size();a++)
            {
               ExprType type = callArgType(inCall->argKinds[a]);
               if (type==etObject)
               {
                  hx::Object *value = CppiaCtx::getSlot<hx::Object *>(slot);
                  ArrayType want = wantedArray(target, a);
                  if (value && want!=arrNotArray)
                     CppiaCtx::setSlot(slot, DynamicToArrayType(value, want));
               }
               slot += callArgSize(inCall->argKinds[a]);
            }
            ctx->pointer = slot;
            runScriptClosure(ctx, inFunction, inCall->args.size(), false);
            if (!ctx->exception && RESULT!=etVoid && target->returnType!=RESULT)
               storeResult(base, (ExprType)RESULT, boxScriptClosureResult(ctx, target));
         }
         else
            storeResult(base, (ExprType)RESULT, inCall->runJitBoxed(ctx, inFunction, base));
      CATCH_NATIVE
      ctx->pointer = oldPointer;
      ctx->frame = base;
   }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      // A call with a type is made for that type and converted to what is wanted, as
      //  runFloat and runString convert it: an Int where a Float is, as for an
      //  operand beside a Float, an Int or Float where a String is. A Bool call's
      //  Int is made 0 or 1, as runInt makes it
      bool wantsOther = destType==etInt || destType==etFloat || destType==etString;
      if (resultType==etInt && wantsOther && (destType!=etInt || resultBool))
      {
         genCall(compiler, sJitTemp0, etInt);
         if (resultBool)
         {
            JumpId isZero = compiler->compare(cmpI_EQUAL, sJitTemp0.as(jtInt), (int)0);
            compiler->move(sJitTemp0.as(jtInt), 1);
            compiler->comeFrom(isZero);
         }
         compiler->convert(sJitTemp0, etInt, inDest, destType, resultBool);
         return;
      }
      if (resultType==etFloat && wantsOther && destType!=etFloat)
      {
         genCall(compiler, sJitTempF0, etFloat);
         compiler->convert(sJitTempF0, etFloat, inDest, destType);
         return;
      }
      genCall(compiler, inDest, destType);
   }

   void genCall(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType)
   {
      JitTemp functionObject(compiler, jtPointer);
      func->genCode(compiler, functionObject, etObject );

      {
      AutoFramePos frame(compiler);

      // A slot for this, which a script closure fills, then each argument as the call
      //  has it
      compiler->addFrame(etObject);
      for(int a=0;a<args.size();a++)
      {
         ExprType type = callArgType(argKinds[a]);
         args[a]->genCode(compiler, JitFramePos(compiler->getCurrentFrameSize(),type), type);
         compiler->addFrame(type);
      }
      // restore frame size
      }

      int framePos = compiler->getCurrentFrameSize();
      compiler->add(sJitCtxFrame, sJitFrame, framePos);

      ExprType resultType = destType==etNull ? etVoid : destType;

      // A script closure whose function takes these arguments, and gives the result
      //  wanted, as they are, and is compiled, is called as a direct call calls,
      //  with its result where the general way leaves one. The checks and the copy
      //  of its captured variables are in line, so the call makes no other
      //  A call that wants an object, as one whose result is an operand of an operator
      //  does, since Haxe writes a call's result without its type, takes a result of
      //  any type and boxes it as the general way boxes it
      std::vector<JumpId> general;
      bool boxResult = resultType==etObject;
      int signature = internCallSignature(resultType==etVoid || boxResult ? argSignature : argSignature + callReturnCode(resultType));
      bool returns = resultType!=etVoid && !boxResult;
      // A call through a local that only ever holds closures of one function is
      //  checked here, once: its signature is the call's, or the call goes the
      //  way of any other. That function compiles now, with the function calling
      //  it, rather than on its first call, so its code is known
      ScriptCallable *known = knownTarget;
      if (known && ((returns ? known->callSigFull : known->callSigArgs)!=signature || (boxResult && known->returnType==etVoid)))
         known = 0;
      if (known && !known->getCompiled())
         known->compile();
      if (known && known->getCompiled())
         genKnownClosureCall(compiler, functionObject, framePos, known, general, boxResult);
      else
         genScriptClosureCall(compiler, functionObject, framePos, signature, returns, general, boxResult);
      compiler->setMaxPointer();
      JumpId called = compiler->jump();
      for(int i=0;i<general.size();i++)
         compiler->comeFrom(general[i]);

      void *helper = 0;
      switch(resultType)
      {
         case etInt: helper = (void *)runJit<etInt>; break;
         case etFloat: helper = (void *)runJit<etFloat>; break;
         case etString: helper = (void *)runJit<etString>; break;
         case etObject: helper = (void *)runJit<etObject>; break;
         default: helper = (void *)runJit<etVoid>;
      }
      compiler->callNative(helper, sJitCtx, functionObject, JitVal((void *)this));
      compiler->comeFrom(called);

      compiler->checkException();
      if (resultType!=etVoid)
         compiler->convertResult( resultType, inDest, destType );
   }
   #endif
};



struct CallMember : public CppiaExpr
{
   int classId;
   int fieldId;
   CppiaExpr *thisExpr;
   Expressions args;
   bool    callSuperField;

   CallMember(CppiaStream &stream,MemberCallType inCall)
   {
      classId = stream.getTypeId();
      fieldId = inCall==callSuperNew ? 0 : stream.getStringId();
      //CPPIALOG("fieldId = %d (%s)\n",fieldId,stream.module->strings[ fieldId ].out_str());
      int n = stream.getInt();
      thisExpr = inCall==callObject ? createCppiaExpr(stream) : 0;
      callSuperField = inCall==callSuper;
      ReadExpressions(args,stream,n);
   }

   CppiaExpr *linkSuperCall(CppiaModule &inModule)
   {
      TypeData *type = inModule.types[classId];

      if (type->cppiaClass)
      {
         // Haxe only calls a constructor a class has or inherits, and a script
         //  class without one has its script super class's, so only a
         //  malformed file calls one where neither has any
         if (!type->cppiaClass->newFunc)
            throw "Super constructor call on a class with no constructor";
         // A class's constructor calls its own super class's. Any other script
         //  class's ran on an instance laid out for this one, past its end. A
         //  class with no constructor of its own links the one it inherits, so
         //  the call may be to the super class of any class it extends
         if (inModule.linkingClass)
         {
            bool ancestor = false;
            for(CppiaClassInfo *c=inModule.linkingClass; c && !ancestor; c=c->superType ? c->superType->cppiaClass : 0)
               ancestor = classId==c->superId;
            if (!ancestor)
               throw "Super constructor call to a class that is not the super class";
         }
         //CPPIALOG("Using cppia super %p %p\n", type->cppiaClass->newFunc, type->cppiaClass->newFunc->funExpr);
         CppiaExpr *replace = new CallFunExpr( this, 0, (ScriptCallable*)type->cppiaClass->newFunc->funExpr, args, true );
         replace->link(inModule);
         delete this;
         return replace;
      }
      //CPPIALOG("Using haxe super\n");
      HaxeNativeClass *superReg = HaxeNativeClass::findClass(type->name.utf8_str());
      if (!superReg)
      {
         CPPIALOG("No class registered for %s\n", type->name.out_str());
         throw "Unknown super call";
      }
      if (!superReg->construct.execute)
      {
         //CPPIALOG("Call super - nothing to do...\n");
         CppiaExpr *replace = new CppiaExpr(this);
         delete this;
         return replace;
      }
      CppiaExpr *replace = new CallHaxe( this, superReg->construct,0, args );
      replace->link(inModule);
      delete this;
      return replace;
   }



   const char *getName() HXCPP_OVERRIDE { return "CallMember"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (fieldId==0)
         return linkSuperCall(inModule);

      TypeData *type = inModule.types[classId];
      String field = inModule.strings[fieldId];

      //CPPIALOG("  linking call %s::%s\n", type->name.out_str(), field.out_str());

      CppiaExpr *replace = 0;

      if (type->arrayType)
      {
         replace = createArrayBuiltin(this, type->arrayType, thisExpr, field, args);
         if (!replace)
         {
            if (field!=HX_CSTRING("__SetField") && field!=HX_CSTRING("__Field") && field!=HX_CSTRING("__Index"))
            {
               inModule.linkMiss(this, std::string("Array.") + field.c_str());
               thisExpr = thisExpr ? thisExpr->link(inModule) : 0;
               LinkExpressions(args,inModule);
               return this;
            }
         }
      }


      if (!replace && type->cppiaClass)
      {
         if (callSuperField)
         {
            // Bind now ...
            ScriptCallable *func = (ScriptCallable *)type->cppiaClass->findFunction(false, fieldId) ;
            if (func)
               replace = new CallFunExpr( this, thisExpr, func, args, true );
         }
         else
         {
            int vtableSlot = type->cppiaClass->findFunctionSlot(fieldId);

            //CPPIALOG("   vslot %d\n", vtableSlot);
            if (vtableSlot!=-1)
            {
               CppiaFunction *funcProto = type->cppiaClass->findVTableFunction(fieldId);
               int scriptPos = type->cppiaClass->getScriptVTableOffset();
               replace = new CallMemberVTable( this, thisExpr, vtableSlot, scriptPos, funcProto, type->cppiaClass->isInterface, args );
            }
         }

         // Try interface function implemented in host only...
         if (!replace)
         {
            std::vector<ScriptNamedFunction *> &nativeInterfaceFuncs = type->cppiaClass->nativeInterfaceFunctions;
            for(int i=0;i<nativeInterfaceFuncs.size();i++)
            {
               if (!strcmp(nativeInterfaceFuncs[i]->name,field.utf8_str()))
               {
                  //CPPIALOG(" found native interface function %s\n", field.out_str() );
                  replace = new CallHaxe( this, *nativeInterfaceFuncs[i], thisExpr, args, false, false, type->name );
                  break;
               }
            }
         }
      }
      if (!replace && type->haxeBase)
      {
         ScriptNamedFunction func = type->haxeBase->findFunction(field.utf8_str());
         if (func.signature)
         {
            if (callSuperField && !func.superExecute)
               CPPIALOG("Warning - calling super host '%s' from cppia can lead to infinte recursion\n", field.utf8_str());

            //CPPIALOG(" found function %s\n", func.signature );
            CallHaxe *call = new CallHaxe( this, func, thisExpr, args, false, callSuperField && func.superExecute, type->name);
            call->setReceiver(type->cppiaClass, type->haxeBase);
            call->setEntries(type->haxeBase);
            replace = call;
         }
      }

      if (!replace && type->interfaceBase)
      {
         ScriptNamedFunction func = type->interfaceBase->findFunction(field.utf8_str());
         if (func.signature)
         {
            //CPPIALOG(" found function %s\n", func.signature );
            replace = new CallHaxe( this, func, thisExpr, args, false, false, type->name );
         }
      }

      // A host class the compiler wrote no script functions for: a private class, or
      //  the class behind an abstract, reached through code inlined into the script
      if (!replace && !callSuperField && !type->cppiaClass && type->haxeClass.mPtr)
      {
         ScriptNamedFunction func = HaxeNativeClass::findScriptCall(type->haxeClass, field, false);
         if (func.signature)
            replace = new CallHaxe( this, func, thisExpr, args, false, false, type->name );
      }

      if (!replace && type->name==HX_CSTRING("String"))
      {
         replace = createStringBuiltin(this, thisExpr, field, args);
      }

      if (!replace && field==HX_CSTRING("__Index"))
      {
         replace = new CallGetIndex(this, thisExpr);
      }
      if (!replace && field==HX_CSTRING("__SetField") && args.size()==3)
      {
         #ifdef CPPIA_JIT
         throw "Old cppia bytecode not supported by jit (__SetField)";
         #endif
         replace = new CallSetField(this, thisExpr, args[0], args[1], args[2]);
      }
      if (!replace && field==HX_CSTRING("__Field") && args.size()==2)
      {
         #ifdef CPPIA_JIT
         throw "Old cppia bytecode not supported by jit (__Field)";
         #endif
         replace = new CallGetField(this, thisExpr, args[0], args[1]);
      }

      if (!replace && type->haxeBase &&
             (type->name == HX_CSTRING("haxe.ds.IntMap") ||
              type->name == HX_CSTRING("haxe.ds.StringMap") ||
              type->name == HX_CSTRING("haxe.ds.ObjectMap") ) )
      {
         const char *baseFunc = 0;
         if (field.raw_ptr()[0] == 's')
            baseFunc = "set";
         else if (field.raw_ptr()[0] == 'g')
            baseFunc = "get";

         if (baseFunc)
         {
            ScriptFunction func = type->haxeBase->findFunction(baseFunc);
            if (func.signature)
            {
               //CPPIALOG(" replacing %s.%s, signature %s\n", type->name.out_str(), field.out_str(), func.signature);
               replace = new CallHaxe( this, func, thisExpr, args );
            }
         }
      }

      if (replace)
      {
         replace->link(inModule);
         delete this;
         return replace;
      }

      // A typed call that found nothing to bind to: if the host class has no
      //  such member either, the dynamic call would only fail when it ran
      if (!type->isDynamic && !type->cppiaClass && hostLacksField(type->haxeClass, field, false))
      {
         inModule.linkMiss(this, std::string(type->name.c_str()) + "." + field.c_str());
         thisExpr = thisExpr ? thisExpr->link(inModule) : 0;
         LinkExpressions(args,inModule);
         return this;
      }

      {
         // The script named a host class, so this call could have been typed
         if (!type->isDynamic && !type->cppiaClass && type->haxeClass.mPtr)
            HaxeNativeClass::callByName(type->name, field);
         replace = new Call( this, fieldId, thisExpr, args );
         replace->link(inModule);
         delete this;
         return replace;
      }

      /*
      CPPIALOG("Could not link %s::%s\n", type->name.c_str(), field.out_str() );
      CPPIALOG("%p %p\n", type->cppiaClass, type->haxeBase);
      if (type->cppiaClass)
         type->cppiaClass->dump();
      if (type->haxeBase)
         type->haxeBase->dump();
      inModule.where(this);
      throw "Bad linkage";

      return this;
      */
   }
};





inline hx::Object *CheckNotNull(hx::Object *inPtr)
{
   CPPIA_CHECK(inPtr);
   return inPtr;
}

template<typename T, int REFMODE>
struct MemReference : public CppiaExpr
{
   int  offset;
   T *pointer;
   CppiaExpr *object;
   // For a script's own variable that is an array, where only arrays of its type go
   ArrayType arrayType;


   // A stack slot wider than 4 bytes can be unaligned (see
   //  StackContext::getSlot), so its value is copied out; fields, statics and
   //  4-byte slots are aligned and read in place
   #define MEMGETVAL \
     ( REFMODE==locStack && alignof(T)>4 ? CppiaCtx::getSlot<T>(ctx->frame + offset) : \
     *(T *)( \
         ( REFMODE==locObj      ?(char *)CheckNotNull(object->runObject(ctx)) : \
           REFMODE==locAbsolute ?(char *)pointer : \
           REFMODE==locThis     ?(char *)ctx->getThis() : \
                                 (char *)ctx->frame \
         ) + offset ) )

   #define MEMGETPTR \
      (T *)( \
         ( REFMODE==locObj      ?(char *)CheckNotNull(object->runObject(ctx)) : \
           REFMODE==locAbsolute ?(char *)pointer : \
           REFMODE==locThis     ?(char *)ctx->getThis() : \
                                 (char *)ctx->frame \
         ) + offset )


   MemReference(const CppiaExpr *inSrc, int inOffset, CppiaExpr *inExpr=0)
      : CppiaExpr(inSrc)
   {
      object = inExpr;
      offset = inOffset;
      pointer = 0;
      arrayType = arrNotArray;
   }
   MemReference(CppiaExpr *inSrc, T *inPointer)
      : CppiaExpr(inSrc)
   {
      object = 0;
      offset = 0;
      pointer = inPointer;
      arrayType = arrNotArray;
   }
   ArrayType getArrayType() HXCPP_OVERRIDE { return arrayType; }
   bool isBoolInt() HXCPP_OVERRIDE
   {
      return ExprTypeIsBool<T>::value;
   }

   ExprType getType() HXCPP_OVERRIDE
   {
      return (ExprType) ExprTypeOf<T>::value;
   }
   const char *getName() HXCPP_OVERRIDE { return "MemReference"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (object)
         object = object->link(inModule);
      if (REFMODE==locAbsolute) // Only for string/object?
         inModule.markable.push_back(this);

      return this;
   }

   void mark(hx::MarkContext *__inCtx) HXCPP_OVERRIDE { HX_MARK_MEMBER( *pointer ); }
#ifdef HXCPP_VISIT_ALLOCS
   void visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE { HX_VISIT_MEMBER( *pointer ); }
#endif


   void        runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE { }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      return ValToInt( MEMGETVAL );
   }
   Float       runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      return ValToFloat( MEMGETVAL );
   }
   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE {
      T t = MEMGETVAL;
      BCR_CHECK;
      if (isBoolInt())
         return ValToString( t ? true : false );
      return ValToString(t);
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (isBoolInt())
         return Dynamic( MEMGETVAL ? true : false ).mPtr;
      return Dynamic( MEMGETVAL ).mPtr;
   }

   #ifdef CPPIA_JIT


   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
     if (REFMODE==locAbsolute)
     {
        compiler->move( sJitTemp0,  JitVal( (void *)pointer ) );
        if (isBoolInt())
        {
           compiler->move( sJitTemp0, sJitTemp0.star(jtByte,0) );
           compiler->convert( sJitTemp0,getType(),inDest, destType, true );
        }
        else
           compiler->convert( sJitTemp0.star(jtPointer,0), getType(),inDest, destType );
     }
     else if (REFMODE==locObj)
     {
        object->genCode( compiler, sJitTemp2, etObject );
        genNullReferenceExceptionCheck(compiler, sJitTemp2);

        if (isBoolInt())
        {
           compiler->move( sJitTemp2, sJitTemp2.star(jtByte,offset) );
           compiler->convert( sJitTemp2,getType(),inDest, destType, true );
        }
        else
           compiler->convert( sJitTemp2.star(jtPointer,offset) ,getType(),inDest, destType );
     }
     else if (REFMODE==locThis)
     {
        JitThisPos target(offset, isBoolInt() ? jtByte : getJitType(getType()) );
        compiler->convert( target,getType(),inDest, destType, isBoolInt() );
     }
     else
     {
        // An Int or Float local can be in a register
        JitVal target = isBoolInt() ? (JitVal)JitFramePos(offset, jtByte) :
                                      compiler->local(offset, getJitType(getType()));
        compiler->convert( target,getType(),inDest, destType, isBoolInt() );
     }
   }

   JitVal genOperand(CppiaCompiler *compiler, ExprType inType, bool inAcrossCode) HXCPP_OVERRIDE
   {
      if (isBoolInt() || inType!=getType() || (inType!=etInt && inType!=etFloat))
         return JitVal();
      if (REFMODE==locStack)
         return compiler->local(offset, getJitType(inType));
      // A call can change a field
      if (REFMODE==locThis && !inAcrossCode)
         return JitThisPos(offset, getJitType(inType));
      return JitVal();
   }
   #endif


   CppiaExpr  *makeSetter(AssignOp op,CppiaExpr *value) HXCPP_OVERRIDE;
   CppiaExpr  *makeCrement(CrementOp inOp) HXCPP_OVERRIDE;
};



/*
CppiaExpr *createStaticAccess(CppiaExpr *inSrc,ExprType inType, void *inPtr)
{
   switch(inType)
   {
      case etInt : return new MemReference<int,locAbsolute>(inSrc, (int *)inPtr );
      case etFloat : return new MemReference<Float,locAbsolute>(inSrc, (Float *)inPtr );
      case etString : return new MemReference<String,locAbsolute>(inSrc, (String *)inPtr );
      case etObject : return new MemReference<hx::Object *,locAbsolute>(inSrc, (hx::Object **)inPtr );
      default:
         return 0;
   }
}
*/

CppiaExpr *createStaticAccess(CppiaExpr *inSrc,FieldStorage inType, void *inPtr, ArrayType inArrayType)
{
   switch(inType)
   {
      case fsBool : return new MemReference<bool,locAbsolute>(inSrc, (bool *)inPtr );
      case fsInt : return new MemReference<int,locAbsolute>(inSrc, (int *)inPtr );

      case fsByte : return new MemReference<unsigned char,locAbsolute>(inSrc, (unsigned char *)inPtr );
      case fsFloat : return new MemReference<Float,locAbsolute>(inSrc, (Float *)inPtr );
      case fsString : return new MemReference<String,locAbsolute>(inSrc, (String *)inPtr );
      case fsObject :
         {
            MemReference<hx::Object *,locAbsolute> *result = new MemReference<hx::Object *,locAbsolute>(inSrc, (hx::Object **)inPtr );
            result->arrayType = inArrayType;
            return result;
         }
      default:
         return 0;
   }
}


#ifdef CPPIA_JIT

static void SLJIT_FUNC stringCat(String *ioValue, String *inValue)
{
   // Not +=, which skips a null right-hand side
   JitStore(ioValue, JitLoad(ioValue) + JitLoad(inValue));
}

static hx::Object * SLJIT_FUNC dynamicCatString(hx::Object *inLeft, String *inRight)
{
   TRY_NATIVE
   return Dynamic( Dynamic(inLeft) + JitLoad(inRight) ).mPtr;
   CATCH_NATIVE
   return 0;
}


template<bool KNOWN_NUMBER>
static hx::Object * SLJIT_FUNC dynamicCatDynamic(hx::Object *inLeft, hx::Object *inRight)
{
   TRY_NATIVE
   return addDynamics(Dynamic(inLeft), Dynamic(inRight), KNOWN_NUMBER).mPtr;
   CATCH_NATIVE
   return 0;
}

static int SLJIT_FUNC modIntFloat(int inI, double *inMod)
{
   return hx::Mod(inI, JitLoad(inMod));
}


static void SLJIT_FUNC modFloatFloat(double *ioVal, double *inMod)
{
   JitStore(ioVal, hx::Mod(JitLoad(ioVal), JitLoad(inMod)));
}


static hx::Object * SLJIT_FUNC modObjectFloat(hx::Object *inVal, double *inMod)
{
   return Dynamic(hx::Mod(Dynamic(inVal), JitLoad(inMod))).mPtr;
}


// The value of a compound assignment as inType, read in place when it takes no
//  code to find, or found into inScratch
static JitVal genSetterValue(CppiaCompiler *compiler, CppiaExpr *inExpr, ExprType inType, const JitVal &inScratch)
{
   JitVal value = inExpr->genOperand(compiler, inType, false);
   if (value.valid())
      return value;
   inExpr->genCode(compiler, inScratch, inType);
   return inScratch;
}

void genBitOpSet(CppiaCompiler *compiler, BitOp bitOp, const JitVal &ioValue, ExprType exprType, CppiaExpr *inExpr)
{
   if (exprType==etInt)
   {
      JitVal value = genSetterValue(compiler, inExpr, etInt, sJitTemp2);
      compiler->bitOp(bitOp, ioValue, ioValue, value);
   }
   else
   {
      JitTemp ival(compiler, etInt);
      compiler->convert(ioValue, exprType, ival, etInt);
      inExpr->genCode(compiler, sJitTemp2, etInt);

      compiler->bitOp(bitOp, sJitTemp0.as(jtInt), ival, sJitTemp2);
      compiler->convert(sJitTemp0, etInt, ioValue, exprType);
   }
}

void genSetter(CppiaCompiler *compiler, const JitVal &ioValue, ExprType exprType, AssignOp inOp, CppiaExpr *inExpr)
{
   switch(inOp)
   {
      case aoMult:
         if (exprType==etInt)
         {
            JitVal value = genSetterValue(compiler, inExpr, etInt, sJitTemp0);
            compiler->mult(ioValue, value, ioValue,false);
         }
         else if (exprType==etFloat)
         {
            JitVal value = genSetterValue(compiler, inExpr, etFloat, sJitTempF0);
            compiler->mult(ioValue, value, ioValue,true);
         }
         else
         {
            // Convert the value first, as -= and /= do: the conversion is a
            // native call, which may change every float scratch register
            JitTemp fval(compiler, jtFloat);
            compiler->convert(ioValue, exprType, fval, etFloat);
            inExpr->genCode(compiler, sJitTempF0, etFloat);
            compiler->mult(sJitTempF0, sJitTempF0, fval, true);
            compiler->convert(sJitTempF0, etFloat, ioValue, exprType);
         }
         break;


      case aoMod:
         {
            JitTemp fval(compiler, jtFloat);
            inExpr->genCode(compiler, fval, etFloat);
            if (exprType==etInt)
            {
               compiler->callNative( (void *)modIntFloat,  ioValue, fval );
               compiler->move(ioValue, sJitReturnReg.as(jtInt) );
            }
            else if (exprType==etFloat)
            {
               compiler->callNative( (void *)modFloatFloat,  ioValue, fval );
            }
            else if (exprType==etObject)
            {
               compiler->callNative( (void *)modObjectFloat,  ioValue, fval );
               compiler->move(ioValue, sJitReturnReg);
            }
         }
         break;

      case aoAdd:
         if (exprType==etInt)
         {
            JitVal value = genSetterValue(compiler, inExpr, etInt, sJitTemp0);
            compiler->add(ioValue, value, ioValue);
         }
         else if (exprType==etFloat)
         {
            JitVal value = genSetterValue(compiler, inExpr, etFloat, sJitTempF0);
            compiler->add(ioValue, value, ioValue);
         }
         else if (exprType==etString)
         {
            JitTemp sval(compiler,jtString);
            inExpr->genCode(compiler, sval, etString);
            compiler->callNative((void *)stringCat, ioValue, sval );
         }
         else if (exprType==etObject)
         {
            if (inExpr->getType()==etString)
            {
               JitTemp sval(compiler,jtString);
               inExpr->genCode(compiler, sval, etString);
               compiler->callNative((void *)dynamicCatString, ioValue.as(jtPointer), sval );
               compiler->checkException();
            }
            else
            {
               inExpr->genCode(compiler, sJitArg1, etObject);
               void *func = isKnownNumber(inExpr) ? (void *)dynamicCatDynamic<true> : (void *)dynamicCatDynamic<false>;
               compiler->callNative(func, ioValue, sJitArg1.as(jtPointer) );
               compiler->checkException();
            }
            compiler->move(ioValue, sJitReturnReg.as(jtPointer) );
         }
         break;

      case aoSub:
         if (exprType==etInt)
         {
            JitVal value = genSetterValue(compiler, inExpr, etInt, sJitTemp0);
            compiler->sub(ioValue, ioValue, value, false);
         }
         else if (exprType==etFloat)
         {
            JitVal value = genSetterValue(compiler, inExpr, etFloat, sJitTempF0);
            compiler->sub(ioValue, ioValue, value, true);
         }
         else
         {
            JitTemp fval(compiler, jtFloat);
            compiler->convert(ioValue, exprType, fval, etFloat);
            inExpr->genCode(compiler, sJitTempF0, etFloat);
            compiler->sub(sJitTempF0, fval, sJitTempF0, true);
            compiler->convert(sJitTempF0, etFloat, ioValue, exprType);
         }
         break;


      case aoDiv:
         if (exprType==etFloat)
         {
            JitVal value = genSetterValue(compiler, inExpr, etFloat, sJitTempF0);
            compiler->fdiv(ioValue, ioValue, value);
         }
         else
         {
            JitTemp fval(compiler, jtFloat);
            compiler->convert(ioValue, exprType, fval, etFloat);

            inExpr->genCode(compiler, sJitTempF0, etFloat);

            compiler->fdiv(sJitTempF0, fval, sJitTempF0);
            compiler->convert(sJitTempF0, etFloat, ioValue, exprType );
         }
         break;

      case aoAnd: genBitOpSet(compiler, bitOpAnd, ioValue, exprType, inExpr); break;
      case aoOr: genBitOpSet(compiler, bitOpOr, ioValue, exprType, inExpr); break;
      case aoXOr: genBitOpSet(compiler, bitOpXOr, ioValue, exprType, inExpr); break;
      case aoShl: genBitOpSet(compiler, bitOpShiftL, ioValue, exprType, inExpr); break;
      case aoShr: genBitOpSet(compiler, bitOpShiftR, ioValue, exprType, inExpr); break;
      case aoUShr: genBitOpSet(compiler, bitOpUSR, ioValue, exprType, inExpr); break;

      default:
         inExpr->genCode(compiler, sJitTemp2, etInt);
         CPPIALOG("Gen setter %d\n", inOp);
   }
}
#endif

#ifdef HXCPP_GC_GENERATIONAL

template<typename T>
inline static bool isPointerObject(T *) { return false; }
inline static bool isPointerObject(hx::Object **) { return true; }
inline static bool isPointerObject(String *) { return true; }
template<typename T>
inline static void * getPointerFrom(T *) { return 0; }
inline static void * getPointerFrom(hx::Object **o) { return *o; }
inline static void * getPointerFrom(String *s) { return (void *)s->raw_ptr(); }

  #define MEM_WB_CHECK \
     if (isPointerObject(t)) {\
        if (REFMODE==locThis) { \
           hx::Object *thiz = ctx->getThis(); \
           HX_OBJ_WB_CTX(thiz,getPointerFrom(t),ctx); \
        }  \
        else if (REFMODE==locObj) { \
           hx::Object *obj = (hx::Object *)( (char *)(t) - offset ); \
           HX_OBJ_WB_CTX(obj,getPointerFrom(t),ctx); \
        } \
     }

#else
  #define MEM_WB_CHECK
#endif

#if defined(HXCPP_GC_GENERATIONAL) && defined(CPPIA_JIT)
static void SLJIT_FUNC pushWriteBarrier(hx::StackContext *inCtx, hx::Object *inObj)
{
   hx::BarrierRemember(inObj);
   inCtx->pushReferrer(inObj);
}


// objVal - should not be sJitTemp1
void genWriteBarrier(CppiaCompiler *compiler, JitReg objVal, JitVal valuePtr)
{

   // unsigned char mark =  ((unsigned char *)(obj))[ HX_ENDIAN_MARK_ID_BYTE] != ctx->byteMarkId
   compiler->move(sJitTemp1, objVal.star(jtByte, HX_ENDIAN_MARK_ID_BYTE) );
   JumpId newMark = compiler->compare(cmpI_NOT_EQUAL,sJitTemp1,sJitCtx.star(jtInt, offsetof(hx::StackContext,byteMarkId)));

   compiler->move(sJitTemp1, valuePtr );

   // Value != 0
   JumpId nullValue = compiler->compare(cmpP_ZERO, sJitTemp1.as(jtPointer),0);
   compiler->move(sJitTemp1, sJitTemp1.star(jtByte, HX_ENDIAN_MARK_ID_BYTE) );
   JumpId notNursery = compiler->compare(cmpI_NOT_ZERO, sJitTemp1, 0);

   // TODO - not use temp?
   JitTemp tmpObj(compiler, jtPointer);
   compiler->move(tmpObj, objVal);
   compiler->callNative( (void *)pushWriteBarrier, sJitCtx, tmpObj );

   compiler->comeFrom(notNursery);
   compiler->comeFrom(nullValue);
   compiler->comeFrom(newMark);
}


#endif


// What a setter or crement changes: the value in place for a field, a static
//  or a stack slot that is always aligned, as an Int is, or a copy of a wider
//  stack slot, which can be unaligned, written back once the operation is done.
//  One that an exception, a break, a continue or a return cuts short writes
//  nothing: what its value did to the same slot stays, as in x = { x = 5; break; }
template<typename T, int REFMODE>
struct MemSlot
{
   enum { COPY = REFMODE==locStack && alignof(T)>4 };
   T *ptr;
   T copy;

   MemSlot(T *inPtr) : ptr(inPtr)
   {
      if (COPY)
         memcpy((void *)&copy, ptr, sizeof(T));
   }
   T &get() { return COPY ? copy : *ptr; }
   void store(CppiaCtx *ctx)
   {
      if (COPY && !ctx->breakContReturn && !ctx->exception)
         memcpy((void *)ptr, (const void *)&copy, sizeof(T));
   }
};

template<typename T, int REFMODE, typename Assign>
struct MemReferenceSetter : public CppiaExpr
{
   int offset;
   T         *pointer;
   CppiaExpr *object;
   CppiaExpr *value;
   AssignOp  op;
   #ifdef CPPIA_JIT
   // Whether finding the value of a compound assignment to a local writes that
   //  local, which the jit's first pass over the function sees
   bool      valueWritesTarget;
   #endif


   MemReferenceSetter(MemReference<T,REFMODE> *inSrc, CppiaExpr *inValue, AssignOp inOp)
       : CppiaExpr(inSrc), op(inOp)
   {
      offset = inSrc->offset;
      object = inSrc->object;
      pointer = inSrc->pointer;
      value = inValue;
      #ifdef CPPIA_JIT
      valueWritesTarget = true;
      #endif
   }
   ExprType getType() HXCPP_OVERRIDE
   {
      return (ExprType) ExprTypeOf<T>::value;
   }

   // The value of b = true is a Bool, though it is held as an Int
   bool isBoolInt() HXCPP_OVERRIDE { return ExprTypeIsBool<T>::value; }
   const char *getName() HXCPP_OVERRIDE { return "MemReferenceSetter"; }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      BCR_VCHECK;
      Assign::run(slot.get(), ctx, value);
      slot.store(ctx);
      MEM_WB_CHECK;
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      BCR_CHECK;
      int val = ValToInt( Assign::run(slot.get(),ctx, value ) );
      slot.store(ctx);
      MEM_WB_CHECK;
      return val;
   }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      BCR_CHECK;
      Float val = ValToFloat( Assign::run(slot.get(),ctx, value) );
      slot.store(ctx);
      MEM_WB_CHECK;
      return val;
   }
   ::String runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      BCR_CHECK;
      String val = ValToString( Assign::run(slot.get(),ctx, value) );
      slot.store(ctx);
      MEM_WB_CHECK;
      return val;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      BCR_CHECK;
      Dynamic result( Assign::run(slot.get(),ctx,value) );
      slot.store(ctx);
      MEM_WB_CHECK;
      return result.mPtr;
   }

   void mark(hx::MarkContext *__inCtx) HXCPP_OVERRIDE { HX_MARK_MEMBER( *pointer ); }
#ifdef HXCPP_VISIT_ALLOCS
   void visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE { HX_VISIT_MEMBER( *pointer ); }
#endif

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (REFMODE==locAbsolute) // Only for string/object?
         inModule.markable.push_back(this);
      return this;
   }

   #ifdef CPPIA_JIT
   // The compound assignments genSetter makes on its operand in place, with
   //  the value in a scratch register
   bool directSetter()
   {
      if (getType()==etInt)
         return op==aoAdd || op==aoSub || op==aoMult || op==aoAnd || op==aoOr ||
                op==aoXOr || op==aoShl || op==aoShr || op==aoUShr;
      if (getType()==etFloat)
         return op==aoAdd || op==aoSub || op==aoMult || op==aoDiv;
      return false;
   }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      JitType targetType = sizeof(T)==1 ? jtByte : sizeof(T)==2 ? jtShort : getJitType(getType());
      bool useTemp =  targetType == jtByte || targetType==jtShort;

      switch(REFMODE)
      {
         case locObj:
            {
            JitTemp tmpObject(compiler,jtPointer);
            object->genCode(compiler, tmpObject, etObject);
            genNullReferenceExceptionCheck(compiler, tmpObject);
            JitTemp tmpVal(compiler,getType());

            if (op==aoSet)
            {
               value->genCode(compiler, tmpVal, getType());
            }
            else
            {
               compiler->move( sJitTemp2,  tmpObject );
               compiler->move( tmpVal, sJitTemp2.star(targetType) + offset );
               genSetter(compiler, tmpVal, getType(), op, value);
            }
            compiler->move( sJitTemp2,  tmpObject );

            compiler->move( sJitTemp2.star(targetType) + offset, tmpVal );

            #ifdef HXCPP_GC_GENERATIONAL
            if (isPointerObject((T*)0))
               genWriteBarrier(compiler, sJitTemp2, (tmpVal + ((targetType==jtString ? StringOffset::Ptr : 0))).as(jtPointer) );
            #endif

            compiler->convert( tmpVal, getType(), inDest, destType, isBoolInt() );
            }
            break;

         case locThis:
         case locStack:
            {
            JitVal target = REFMODE==locThis ?  (JitVal)JitThisPos(offset, targetType ) :
                            useTemp ?           (JitVal)JitFramePos(offset,targetType ) :
                                                compiler->local(offset, targetType, true);

            if (op!=aoSet && target.position==jposRegister && !valueWritesTarget && directSetter())
            {
               // A local in a register takes the operation in place, which reads
               //  it after finding the value, so only where finding the value
               //  does not write the local: the interpreter reads it before
               genSetter(compiler, target, getType(), op, value);
               compiler->convert( target, getType(),inDest, destType, isBoolInt() );
            }
            else if (op==aoSet)
            {
               if (useTemp)
               {
                  JitTemp tmp(compiler, getType());
                  value->genCode(compiler, tmp, getType());
                  compiler->move(target,tmp);

                  #ifdef HXCPP_GC_GENERATIONAL
                  if (REFMODE==locThis && isPointerObject((T*)0))
                     genWriteBarrier(compiler, sJitThis, targetType==jtString ? (target+StringOffset::Ptr).as(jtPointer) : target );
                  #endif

                  compiler->convert( tmp,getType(),inDest, destType, isBoolInt() );
               }
               else
               {
                  value->genCode(compiler, target, getType());

                  #ifdef HXCPP_GC_GENERATIONAL
                  if (REFMODE==locThis && isPointerObject((T*)0))
                     genWriteBarrier(compiler, sJitThis, targetType==jtString ? (target+StringOffset::Ptr).as(jtPointer) : target );
                  #endif

                  compiler->convert( target,getType(),inDest, destType, isBoolInt() );
               }
            }
            else
            {
               int writesBefore = REFMODE==locStack ? compiler->localWrites(offset) : 0;
               JitTemp tmp(compiler,getType());
               compiler->move(tmp,target);
               genSetter(compiler, tmp, getType(), op, value);
               if (REFMODE==locStack && compiler->countingLocals())
                  valueWritesTarget = compiler->localWrites(offset)!=writesBefore;
               compiler->move(target,tmp);

               #ifdef HXCPP_GC_GENERATIONAL
               if (REFMODE==locThis && isPointerObject((T*)0))
                  genWriteBarrier(compiler, sJitThis, targetType==jtString ? (target+StringOffset::Ptr).as(jtPointer) : target );
               #endif

               compiler->convert( tmp, getType(),inDest, destType, isBoolInt() );
            }
            break;
            }

         case locAbsolute:
            {
            JitTemp tmpVal(compiler,getType());

            if (op==aoSet)
            {
               value->genCode(compiler, tmpVal, getType());
            }
            else
            {
               compiler->move( sJitTemp2,  JitVal( (void *)pointer ) );
               compiler->move( tmpVal, sJitTemp2.star( targetType, offset ) );
               genSetter(compiler, tmpVal, getType(), op, value);
            }

            compiler->move( sJitTemp2,  JitVal( (void *)pointer ) );
            compiler->move( sJitTemp2.star(targetType), tmpVal );

            compiler->convert( tmpVal, getType(), inDest, destType, isBoolInt() );

            }
            break;

         default: CPPIALOG("unknown REFMODE\n");
      }
   }

   #endif

};


template<typename T, int REFMODE>
CppiaExpr *MemReference<T,REFMODE>::makeSetter(AssignOp op,CppiaExpr *value)
{
   switch(op)
   {
      case aoSet:
         return new MemReferenceSetter<T,REFMODE,AssignSet>(this,value,op);
      case aoAdd:
         return new MemReferenceSetter<T,REFMODE,AssignAdd>(this,value,op);
      case aoMult:
         return new MemReferenceSetter<T,REFMODE,AssignMult>(this,value,op);
      case aoDiv:
         return new MemReferenceSetter<T,REFMODE,AssignDiv>(this,value,op);
      case aoSub:
         return new MemReferenceSetter<T,REFMODE,AssignSub>(this,value,op);
      case aoAnd:
         return new MemReferenceSetter<T,REFMODE,AssignAnd>(this,value,op);
      case aoOr:
         return new MemReferenceSetter<T,REFMODE,AssignOr>(this,value,op);
      case aoXOr:
         return new MemReferenceSetter<T,REFMODE,AssignXOr>(this,value,op);
      case aoShl:
         return new MemReferenceSetter<T,REFMODE,AssignShl>(this,value,op);
      case aoShr:
         return new MemReferenceSetter<T,REFMODE,AssignShr>(this,value,op);
      case aoUShr:
         return new MemReferenceSetter<T,REFMODE,AssignUShr>(this,value,op);
      case aoMod:
         return new MemReferenceSetter<T,REFMODE,AssignMod>(this,value,op);
      default: ;
   }
   throw "Bad assign op";
   return 0;
}

#ifdef CPPIA_JIT
static double sOne = 1.0;
static double sMinusOne = -1.0;

static void SLJIT_FUNC objDec(hx::Object **ioVal)
{
   TRY_NATIVE
   JitStore(ioVal, (Dynamic(JitLoad(ioVal))-1).mPtr);
   CATCH_NATIVE
}
static void SLJIT_FUNC objInc(hx::Object **ioVal)
{
   TRY_NATIVE
   JitStore(ioVal, (Dynamic(JitLoad(ioVal))+1).mPtr);
   CATCH_NATIVE
}

static hx::Object * SLJIT_FUNC objPostInc(hx::Object **ioVal)
{
   TRY_NATIVE
   hx::Object *result = JitLoad(ioVal);
   JitStore(ioVal, (Dynamic(JitLoad(ioVal))+1).mPtr);
   return result;
   CATCH_NATIVE
   return 0;
}
static hx::Object * SLJIT_FUNC objPostDec(hx::Object **ioVal)
{
   TRY_NATIVE
   hx::Object *result = JitLoad(ioVal);
   JitStore(ioVal, (Dynamic(JitLoad(ioVal))-1).mPtr);
   return result;
   CATCH_NATIVE
   return 0;
}

static hx::Object * SLJIT_FUNC objPreInc(hx::Object **ioVal)
{
   TRY_NATIVE
   JitStore(ioVal, (Dynamic(JitLoad(ioVal))+1).mPtr);
   return JitLoad(ioVal);
   CATCH_NATIVE
   return 0;
}
static hx::Object * SLJIT_FUNC objPreDec(hx::Object **ioVal)
{
   TRY_NATIVE
   JitStore(ioVal, (Dynamic(JitLoad(ioVal))-1).mPtr);
   return JitLoad(ioVal);
   CATCH_NATIVE
   return 0;
}

#ifdef HXCPP_GC_GENERATIONAL
static void SLJIT_FUNC objDecWb(hx::Object *inObj,int inOffset)
{
   TRY_NATIVE
   hx::Object ** ioVal = (hx::Object **)( (char *)inObj + inOffset );
   *ioVal = (Dynamic(*ioVal)-1).mPtr;
   HX_OBJ_WB_GET(inObj, *ioVal);
   CATCH_NATIVE
}
static void SLJIT_FUNC objIncWb(hx::Object *inObj,int inOffset)
{
   TRY_NATIVE
   hx::Object ** ioVal = (hx::Object **)( (char *)inObj + inOffset );
   *ioVal = (Dynamic(*ioVal)+1).mPtr;
   HX_OBJ_WB_GET(inObj, *ioVal);
   CATCH_NATIVE
}

static hx::Object * SLJIT_FUNC objPostIncWb(hx::Object *inObj,int inOffset)
{
   TRY_NATIVE
   hx::Object ** ioVal = (hx::Object **)( (char *)inObj + inOffset );
   hx::Object *result = *ioVal;
   *ioVal = (Dynamic(result)+1).mPtr;
   HX_OBJ_WB_GET(inObj, *ioVal);
   return result;
   CATCH_NATIVE
   return 0;
}
static hx::Object * SLJIT_FUNC objPostDecWb(hx::Object *inObj,int inOffset)
{
   TRY_NATIVE
   hx::Object ** ioVal = (hx::Object **)( (char *)inObj + inOffset );
   hx::Object *result = *ioVal;
   *ioVal = (Dynamic(result)-1).mPtr;
   HX_OBJ_WB_GET(inObj, *ioVal);
   return result;
   CATCH_NATIVE
   return 0;
}

static hx::Object * SLJIT_FUNC objPreIncWb(hx::Object *inObj,int inOffset)
{
   TRY_NATIVE
   hx::Object ** ioVal = (hx::Object **)( (char *)inObj + inOffset );
   *ioVal = (Dynamic(*ioVal)+1).mPtr;
   HX_OBJ_WB_GET(inObj, *ioVal);
   return *ioVal;
   CATCH_NATIVE
   return 0;
}
static hx::Object * SLJIT_FUNC objPreDecWb(hx::Object *inObj,int inOffset)
{
   TRY_NATIVE
   hx::Object ** ioVal = (hx::Object **)( (char *)inObj + inOffset );
   *ioVal = (Dynamic(*ioVal)-1).mPtr;
   HX_OBJ_WB_GET(inObj, *ioVal);
   return *ioVal;
   CATCH_NATIVE
   return 0;
}

#endif

#endif

template<typename T, int REFMODE,typename CREMENT>
struct MemReferenceCrement : public CppiaExpr
{
   int offset;
   T   *pointer;
   CppiaExpr *object;
   const char *getName() HXCPP_OVERRIDE { return "MemReferenceCrement"; }

   MemReferenceCrement(MemReference<T,REFMODE> *inSrc) : CppiaExpr(inSrc)
   {
      offset = inSrc->offset;
      object = inSrc->object;
      pointer = inSrc->pointer;
   }
   ExprType getType() HXCPP_OVERRIDE
   {
      return (ExprType) ExprTypeOf<T>::value;
   }

   void        runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      CREMENT::run(slot.get());
      slot.store(ctx);
      MEM_WB_CHECK;
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      BCR_CHECK;
      int result = ValToInt( CREMENT::run(slot.get()) );
      slot.store(ctx);
      MEM_WB_CHECK;
      return result;
   }
   Float       runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      BCR_CHECK;
      Float result = ValToFloat( CREMENT::run(slot.get()));
      slot.store(ctx);
      MEM_WB_CHECK;
      return result;
   }
   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      BCR_CHECK;
      String result = ValToString( CREMENT::run(slot.get()) );
      slot.store(ctx);
      MEM_WB_CHECK;
      return result;
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE {
      T *t = MEMGETPTR;
      MemSlot<T,REFMODE> slot(t);
      BCR_CHECK;
      Dynamic result( CREMENT::run(slot.get()) );
      slot.store(ctx);
      MEM_WB_CHECK;
      return result.mPtr;
   }


   void mark(hx::MarkContext *__inCtx) HXCPP_OVERRIDE { HX_MARK_MEMBER( *pointer ); }
#ifdef HXCPP_VISIT_ALLOCS
   void visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE { HX_VISIT_MEMBER( *pointer ); }
#endif

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (REFMODE==locAbsolute) // Only for string/object?
         inModule.markable.push_back(this);
      return this;
   }


   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      CrementOp op = (CrementOp)CREMENT::OP;
      int diff =  op==coPostDec || op==coPreDec ? -1 : 1;

      JitVal ioPtr;

      switch(REFMODE)
      {
         case locObj:
            object->genCode(compiler, sJitTemp0.as(jtPointer), etObject);
            genNullReferenceExceptionCheck(compiler, sJitTemp0);
            ioPtr = sJitTemp0.star() + offset;
            break;

         case locThis:
            ioPtr = sJitThis.star() + offset;
            break;

         case locAbsolute:
            compiler->move( sJitTemp0,  JitVal( (void *)pointer ) );
            ioPtr =  sJitTemp0.star();
            break;

         case locStack:
            // An Int or Float local can be in a register
            if (getType()==etInt || getType()==etFloat)
               ioPtr = compiler->local(offset, getJitType(getType()), true);
            else
               ioPtr = JitFramePos(offset,jtInt);
            break;
      }

      switch(getType())
      {
         case etInt:
            ioPtr.type = jtInt;
            if ( inDest.type==jtVoid && ioPtr.position==jposRegister)
            {
               compiler->add( ioPtr, ioPtr, diff );
            }
            else if ( inDest.type==jtVoid)
            {
               compiler->move( sJitTemp1.as(jtInt), ioPtr );
               compiler->add( ioPtr,  sJitTemp1.as(jtInt), diff );
            }
            else if (op==coPostInc || op==coPostDec)
            {
               if (destType==etInt)
               {
                  compiler->move( sJitTemp1.as(jtInt), ioPtr );
                  compiler->add( ioPtr, sJitTemp1.as(jtInt), diff );
                  compiler->move( inDest, sJitTemp1.as(jtInt) );
               }
               else
               {
                  JitTemp result(compiler, jtInt);
                  compiler->move( result, ioPtr );
                  compiler->add( ioPtr, ioPtr, diff );
                  compiler->convert( result, etInt, inDest, destType );
               }
            }
            else
            {
               if (destType==etInt)
               {
                  compiler->add( sJitTemp1.as(jtInt), ioPtr, diff );
                  compiler->move( ioPtr, sJitTemp1.as(jtInt));
                  compiler->move( inDest, sJitTemp1.as(jtInt));
               }
               else
               {
                  JitTemp result(compiler, jtInt);
                  compiler->add( result, ioPtr, diff );
                  compiler->move( ioPtr, result );
                  compiler->convert(result, etInt, inDest, destType);
               }
            }
            break;

         case etFloat:
            {
            ioPtr.type = jtFloat;
            compiler->move( sJitTemp1, (void *)(diff<0 ? &sMinusOne : &sOne) );
            if ( inDest.type==jtVoid)
            {
               compiler->add( ioPtr,  ioPtr, sJitTemp1.star(etFloat) );
            }
            else if (op==coPostInc || op==coPostDec)
            {
               compiler->move( sJitTempF0, ioPtr );
               compiler->add( ioPtr, sJitTempF0, sJitTemp1.star(etFloat) );
               compiler->convert( sJitTempF0, etFloat, inDest, destType );
            }
            else
            {
               compiler->add( sJitTempF0, ioPtr, sJitTemp1.star(etFloat) );
               compiler->move( ioPtr, sJitTempF0);
               compiler->convert( sJitTempF0, etFloat, inDest, destType );
            }
            }
            break;

         case etObject:
            #ifdef HXCPP_GC_GENERATIONAL
            if (REFMODE==locObj || REFMODE==locThis)
            {
               JitVal obj = REFMODE==locThis ? sJitThis.as(jtPointer) : sJitTemp0.as(jtPointer);
               if ( inDest.type==jtVoid)
               {
                  compiler->callNative( diff<0 ? (void *)objDecWb : (void *)objIncWb, obj, offset );
                  compiler->checkException();
               }
               else
               {
                  void *func = 0;
                  switch(op)
                  {
                     case coPostDec: func = (void *)objPostDecWb; break;
                     case coPreDec: func = (void *)objPreDecWb; break;
                     case coPostInc: func = (void *)objPostIncWb; break;
                     case coPreInc: func = (void *)objPreIncWb; break;
                     default: ;
                  }
                  compiler->callNative(func, obj, offset);
                  compiler->checkException();
                  compiler->convertReturnReg( etObject, inDest, destType );
               }

            }
            else
            #endif
            {
               // Convert to address...
               ioPtr.type = jtString;
               if ( inDest.type==jtVoid)
               {
                  compiler->callNative( diff<0 ? (void *)objDec : (void *)objInc, ioPtr );
                  compiler->checkException();
               }
               else
               {
                  void *func = 0;
                  switch(op)
                  {
                     case coPostDec: func = (void *)objPostDec; break;
                     case coPreDec: func = (void *)objPreDec; break;
                     case coPostInc: func = (void *)objPostInc; break;
                     case coPreInc: func = (void *)objPreInc; break;
                     default: ;
                  }
                  compiler->callNative(func, ioPtr);
                  compiler->checkException();
                  compiler->convertReturnReg( etObject, inDest, destType );
               }
            }
            break;

         default:
            compiler->trace("todo - MemReferenceCrement , non-int");
         // TODO
      }
   }
   #endif

};



template<typename T, int REFMODE>
CppiaExpr *MemReference<T,REFMODE>::makeCrement(CrementOp inOp)
{
   switch(inOp)
   {
      case coPreInc:
         return new MemReferenceCrement<T,REFMODE,CrementPreInc>(this);
      case coPostInc:
         return new MemReferenceCrement<T,REFMODE,CrementPostInc>(this);
      case coPreDec:
         return new MemReferenceCrement<T,REFMODE,CrementPreDec>(this);
      case coPostDec:
         return new MemReferenceCrement<T,REFMODE,CrementPostDec>(this);
      default:
         break;
   }
   throw "bad crement op";
   return 0;
}


struct MemStackFloatSetter : public CppiaExpr
{
   int offset;
   CppiaExpr *value;
   AssignOp op;

   MemStackFloatSetter(const CppiaExpr *inSrc, int inOffset, AssignOp inOp, CppiaExpr *inValue)
      : CppiaExpr(inSrc), offset(inOffset), op(inOp), value(inValue){ }
   ExprType getType() HXCPP_OVERRIDE { return etFloat; }
   const char *getName() HXCPP_OVERRIDE { return "MemStackFloatSetter"; }

   inline Float doRun(CppiaCtx *ctx)
   {
      Float v = value->runFloat(ctx);
      BCR_CHECK;

      void *ptr = (char*)ctx->frame + offset;
      switch(op)
      {
         case aoAdd: v = GetFloatAligned(ptr) + v; break;
         case aoMult: v = GetFloatAligned(ptr) * v; break;
         case aoDiv: v = GetFloatAligned(ptr) / v; break;
         case aoSub: v = GetFloatAligned(ptr) - v; break;
         case aoAnd: v = GetFloatAligned(ptr) && v; break;
         case aoOr: v = GetFloatAligned(ptr) || v; break;
         case aoMod: v = hx::DoubleMod( GetFloatAligned(ptr),  v); break;
         default: ;
      }
      SetFloatAligned(ptr, v);
      return v;
   }


   void        runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE { doRun(ctx); }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE { return doRun(ctx); }
   Float       runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE { return doRun(ctx); }
   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE { return ValToString(doRun(ctx)); }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { return Dynamic(doRun(ctx)).mPtr; }
};


struct MemStackFloatCrement : public CppiaExpr
{
   int offset;
   CrementOp op;

   MemStackFloatCrement(const CppiaExpr *inSrc, int inOffset, CrementOp inOp)
      : CppiaExpr(inSrc), offset(inOffset), op(inOp) { }
   ExprType getType() HXCPP_OVERRIDE { return etFloat; }
   const char *getName() HXCPP_OVERRIDE { return "MemStackFloatCrement"; }

   inline Float doRun(CppiaCtx *ctx)
   {
      void *ptr = (char*)ctx->frame + offset;
      Float v = GetFloatAligned(ptr);
      switch(op)
      {
         case coPreInc: SetFloatAligned(ptr,++v); break;
         case coPostInc: SetFloatAligned(ptr,v+1); break;
         case coPreDec: SetFloatAligned(ptr,--v); break;
         case coPostDec: SetFloatAligned(ptr,v-1); break;
         default: ;
      }
      return v;
   }

   void        runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE { doRun(ctx); }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE { return doRun(ctx); }
   Float       runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE { return doRun(ctx); }
   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE { return ValToString(doRun(ctx)); }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { return Dynamic(doRun(ctx)).mPtr; }
};



struct MemStackFloatReference : public CppiaExpr
{
   int  offset;

   MemStackFloatReference(const CppiaExpr *inSrc, int inOffset)
      : CppiaExpr(inSrc), offset(inOffset) { }

   ExprType getType() HXCPP_OVERRIDE { return etFloat; }
   const char *getName() HXCPP_OVERRIDE { return "MemStackFloatReference"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE { return this; }

   void        runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE { }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE { return GetFloatAligned( ((char *)ctx->frame) + offset ); }
   Float  runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE { return GetFloatAligned( ((char *)ctx->frame) + offset ); }
   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE { return ValToString( GetFloatAligned( ((char *)ctx->frame) + offset )); }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      return Dynamic( GetFloatAligned( ((char *)ctx->frame) + offset ) ).mPtr;
   }

   CppiaExpr  *makeSetter(AssignOp op,CppiaExpr *value) HXCPP_OVERRIDE
   {
      return new MemStackFloatSetter(this, offset, op, value);
   }
   CppiaExpr  *makeCrement(CrementOp inOp) HXCPP_OVERRIDE
   {
      return new MemStackFloatCrement(this, offset, inOp);
   }
};


// A script only reads the length of an array or a String, as Haxe declares it,
//  though untyped lets one that writes it compile. Every position is checked
//  against the length and the storage does not follow it, so a script that set
//  it would reach past the storage. The module fails to load instead
static CppiaExpr *refuseLengthWrite(CppiaModule *inModule, CppiaExpr *inLength, const char *inType)
{
   inModule->linkMiss(inLength, std::string("a write to ") + inType + ".length, which is read-only");
   return new LinkMissExpr(inLength);
}


// The length of a typed array or a String, read in place as a field is
template<int REFMODE>
struct LengthReference : public MemReference<int,REFMODE>
{
   const char  *type;
   CppiaModule *module;
   // What the array read is, or arrNotArray for a String
   ArrayType   ofArray;

   LengthReference(CppiaExpr *inSrc, const char *inType, int inOffset, CppiaExpr *inExpr=0, ArrayType inOfArray=arrNotArray)
      : MemReference<int,REFMODE>(inSrc, inOffset, inExpr), type(inType), module(0), ofArray(inOfArray)
   {
   }
   const char *getName() HXCPP_OVERRIDE { return "length"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      module = &inModule;
      MemReference<int,REFMODE>::link(inModule);
      if (this->object)
         this->object = toArrayOf(this->object, ofArray);
      return this;
   }
   CppiaExpr *makeSetter(AssignOp op,CppiaExpr *inValue) HXCPP_OVERRIDE
   {
      return refuseLengthWrite(module, this, type);
   }
   CppiaExpr *makeCrement(CrementOp inOp) HXCPP_OVERRIDE
   {
      return refuseLengthWrite(module, this, type);
   }
};


// An array whose length a script reads, see checkArrayType
struct ArrayCheck : public CppiaDynamicExpr
{
   CppiaExpr *value;
   ArrayType type;
   void      *vtable;

   ArrayCheck(CppiaExpr *inValue, ArrayType inType) : CppiaDynamicExpr(inValue)
   {
      value = inValue;
      type = inType;
      vtable = getArrayVTable(inType);
   }

   const char *getName() HXCPP_OVERRIDE { return "ArrayCheck"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      value = toArrayOf(value->link(inModule), type);
      return this;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *array = value->runObject(ctx);
      BCR_CHECK;
      if (array && *(void **)array!=vtable)
         checkArrayType(array, type, true);
      return array;
   }
   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (destType!=etObject)
      {
         value->genCode(compiler, inDest, destType);
         return;
      }
      value->genCode(compiler, inDest, etObject);
      genArrayTypeCheck(compiler, inDest, type, true);
   }
   #endif
};


struct VirtualArrayLength : public CppiaIntExpr
{
   CppiaExpr   *thisExpr;
   CppiaModule *module;

   VirtualArrayLength(CppiaExpr *inSrc, CppiaExpr *inThis) : CppiaIntExpr(inSrc)
   {
      thisExpr = inThis;
      module = 0;
   }

   const char *getName() HXCPP_OVERRIDE { return "length"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      module = &inModule;
      thisExpr = toArrayOf(thisExpr->link(inModule), arrAny);
      return this;
   }
   CppiaExpr *makeSetter(AssignOp op,CppiaExpr *inValue) HXCPP_OVERRIDE
   {
      return refuseLengthWrite(module, this, "Array");
   }
   CppiaExpr *makeCrement(CrementOp inOp) HXCPP_OVERRIDE
   {
      return refuseLengthWrite(module, this, "Array");
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      cpp::VirtualArray_obj *obj = (cpp::VirtualArray_obj *)thisExpr->runObject(ctx);
      BCR_CHECK;
      CPPIA_CHECK(obj);
      return obj->get_length();
   }

   #ifdef CPPIA_JIT
   static int SLJIT_FUNC getLen(cpp::VirtualArray_obj *inVArray)
   {
      return inVArray->get_length();
   }
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      thisExpr->genCode(compiler,sJitTemp0,etObject);
      genNullReferenceExceptionCheck(compiler, sJitTemp0);
      compiler->callNative((void *)getLen, sJitTemp0.as(jtPointer));
      compiler->convertReturnReg(etInt, inDest, destType);
   }
   #endif
};


// Sets a host's field or static that holds an object. The script's file does not say what the
//  host declares, so an array that is not of the kind there now, which can be one of another
//  kind than the host's code reads, is set by name, as the host's code for that converts it
struct HostObjectSetter : public CppiaDynamicExpr
{
   CppiaExpr   *object;
   hx::Class   staticClass;
   hx::Object  **pointer;
   int         offset;
   CppiaExpr   *value;
   String      name;

   HostObjectSetter(CppiaExpr *inSrc, CppiaExpr *inObject, hx::Class inClass, hx::Object **inPointer,
                    int inOffset, CppiaExpr *inValue, String inName)
      : CppiaDynamicExpr(inSrc), object(inObject), staticClass(inClass), pointer(inPointer),
        offset(inOffset), value(inValue), name(inName)
   {
   }
   const char *getName() HXCPP_OVERRIDE { return "HostObjectSetter"; }

   void mark(hx::MarkContext *__inCtx) HXCPP_OVERRIDE { HX_MARK_MEMBER(staticClass); HX_MARK_MEMBER(name); }
   #ifdef HXCPP_VISIT_ALLOCS
   void visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE { HX_VISIT_MEMBER(staticClass); HX_VISIT_MEMBER(name); }
   #endif

   hx::Object *store(hx::Object *inObject, hx::Object *inValue)
   {
      hx::Object **slot = pointer ? pointer : (hx::Object **)((char *)inObject + offset);
      if (inValue && inValue->__GetType()==vtArray && !(*slot && *(void **)*slot==*(void **)inValue))
      {
         hx::Object *old = *slot;
         (pointer ? (hx::Object *)staticClass.mPtr : inObject)->__SetField(name, Dynamic(inValue), HX_PROP_NEVER);
         // The code for that leaves out some statics, as an abstract's
         if (*slot!=old)
            return *slot;
      }
      *slot = inValue;
      #ifdef HXCPP_GC_GENERATIONAL
      if (!pointer)
         HX_OBJ_WB_GET(inObject, inValue);
      #endif
      return inValue;
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *obj = 0;
      if (!pointer)
      {
         obj = object ? object->runObject(ctx) : ctx->getThis();
         BCR_CHECK;
         CPPIA_CHECK(obj);
      }
      hx::Object *val = value->runObject(ctx);
      BCR_CHECK;
      return store(obj, val);
   }

   #ifdef CPPIA_JIT
   static hx::Object * SLJIT_FUNC nativeStore(HostObjectSetter *inSetter, hx::Object *inObject, hx::Object *inValue)
   {
      TRY_NATIVE
      return inSetter->store(inObject, inValue);
      CATCH_NATIVE
      return 0;
   }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JitTemp obj(compiler, jtPointer);
      if (pointer)
         compiler->move(obj, (void *)0);
      else if (object)
      {
         object->genCode(compiler, obj, etObject);
         genNullReferenceExceptionCheck(compiler, obj);
      }
      else
         compiler->move(obj, sJitThis);
      value->genCode(compiler, sJitArg2.as(jtPointer), etObject);
      compiler->callNative( (void *)nativeStore, (void *)this, obj, sJitArg2.as(jtPointer) );
      compiler->checkException();
      if (destType!=etVoid && destType!=etNull)
         compiler->convertReturnReg(etObject, inDest, destType);
   }
   #endif
};

template<int REFMODE>
struct HostObjectReference : public MemReference<hx::Object *,REFMODE>
{
   typedef MemReference<hx::Object *,REFMODE> super;
   hx::Class   hostClass;
   String      name;
   CppiaModule *module;

   HostObjectReference(CppiaExpr *inSrc, int inOffset, CppiaExpr *inExpr, hx::Class inClass, String inName)
      : super(inSrc, inOffset, inExpr), hostClass(inClass), name(inName), module(0)
   {
   }
   HostObjectReference(CppiaExpr *inSrc, hx::Object **inPointer, hx::Class inClass, String inName)
      : super(inSrc, inPointer), hostClass(inClass), name(inName), module(0)
   {
   }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      module = &inModule;
      super::link(inModule);
      if (REFMODE!=locAbsolute)
         inModule.markable.push_back(this);
      return this;
   }
   void mark(hx::MarkContext *__inCtx) HXCPP_OVERRIDE
   {
      if (this->pointer)
         super::mark(__inCtx);
      HX_MARK_MEMBER(hostClass);
      HX_MARK_MEMBER(name);
   }
   #ifdef HXCPP_VISIT_ALLOCS
   void visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE
   {
      if (this->pointer)
         super::visit(__inCtx);
      HX_VISIT_MEMBER(hostClass);
      HX_VISIT_MEMBER(name);
   }
   #endif
   CppiaExpr *makeSetter(AssignOp op,CppiaExpr *inValue) HXCPP_OVERRIDE
   {
      // Only a field in the host's lists can be set by name
      Array<String> names = this->pointer ? hostClass->GetClassFields() : hostClass->GetInstanceFields();
      if (op!=aoSet || !names.mPtr || names->Find(name)<0)
         return super::makeSetter(op, inValue);
      HostObjectSetter *result = new HostObjectSetter(this, this->object, hostClass, this->pointer, this->offset,
                                                      inValue, name);
      module->markable.push_back(result);
      return result;
   }
};

CppiaExpr *createHostStaticAccess(CppiaExpr *inSrc, hx::Class inClass, String inName, hx::Object **inPtr)
{
   return new HostObjectReference<locAbsolute>(inSrc, inPtr, inClass, inName);
}


struct GetFieldByLinkage : public CppiaExpr
{
   int         fieldId;
   int         typeId;
   CppiaExpr   *object;

   GetFieldByLinkage(CppiaStream &stream,bool inThisObject)
   {
      typeId = stream.getTypeId();
      fieldId = stream.getStringId();
      object = inThisObject ? 0 : createCppiaExpr(stream);
   }

   const char *getName() HXCPP_OVERRIDE { return "GetFieldByLinkage"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      TypeData *type = inModule.types[typeId];
      String field = inModule.strings[fieldId];
      bool forceNamedAccess = false;

      int offset = 0;
      CppiaExpr *replace = 0;
      FieldStorage storeType = fsUnknown;
      bool hostField = false;
      ArrayType fieldArray = arrNotArray;

      if (type->haxeClass.mPtr)
      {
         const StorageInfo *store = type->haxeClass.mPtr->GetMemberStorage(field);
         if (store)
         {
            offset = store->offset;
            storeType = store->type;
            hostField = true;
            DBGLOG(" found haxe var %s::%s = %d (%d)\n", type->haxeClass->mName.out_str(), field.out_str(), offset, storeType);
         }
      }

      if (!offset && type->cppiaClass)
      {
         CppiaVar *var = type->cppiaClass->findVar(false, fieldId);
         if (var)
         {
            offset = var->offset;
            storeType = var->storeType;
            fieldArray = var->type->arrayType;
            DBGLOG(" found script var %s = %d (%d)\n", field.out_str(), offset, storeType);
         }
      }

      if (offset)
      {
         switch(storeType)
         {
            case fsBool:
               replace = object ?
                     (CppiaExpr*)new MemReference<bool,locObj>(this,offset,object):
                     (CppiaExpr*)new MemReference<bool,locThis>(this,offset);
                  break;
            case fsInt:
               replace = object ?
                     (CppiaExpr*)new MemReference<int,locObj>(this,offset,object):
                     (CppiaExpr*)new MemReference<int,locThis>(this,offset);
                  break;
            case fsFloat:
               replace = object ?
                     (CppiaExpr*)new MemReference<Float,locObj>(this,offset,object):
                     (CppiaExpr*)new MemReference<Float,locThis>(this,offset);
                  break;
            case fsString:
               replace = object ?
                     (CppiaExpr*)new MemReference<String,locObj>(this,offset,object):
                     (CppiaExpr*)new MemReference<String,locThis>(this,offset);
                  break;
            case fsObject:
               // A host field can hold a typed function at API level 500,
               // which a script closure must be converted to on the way in
               // (HaxeFoundation/hxcpp#1324); other object fields hold the
               // object as it is
               if (hostField)
               {
                  #if (HXCPP_API_LEVEL>=500)
                  forceNamedAccess = true;
                  #else
                  replace = object ?
                     (CppiaExpr*)new HostObjectReference<locObj>(this,offset,object,type->haxeClass,field):
                     (CppiaExpr*)new HostObjectReference<locThis>(this,offset,0,type->haxeClass,field);
                  #endif
                  break;
               }
               if (object)
               {
                  MemReference<hx::Object *,locObj> *ref = new MemReference<hx::Object *,locObj>(this,offset,object);
                  ref->arrayType = fieldArray;
                  replace = ref;
               }
               else
               {
                  MemReference<hx::Object *,locThis> *ref = new MemReference<hx::Object *,locThis>(this,offset);
                  ref->arrayType = fieldArray;
                  replace = ref;
               }
               break;
            case fsByte:
            case fsUnknown:
                forceNamedAccess = true;
                break;
         }
      }

      if (!replace && type->arrayType!=arrNotArray && field==HX_CSTRING("length"))
      {
         if (type->arrayType==arrAny)
         {
            replace = new VirtualArrayLength(this, object ? new ArrayCheck(object, arrAny) : object);
         }
         else
         {
            int offset = (int) offsetof( Array_obj<int>, length );
            replace = object ?
               (CppiaExpr*)new LengthReference<locObj>(this,"Array",offset,new ArrayCheck(object, type->arrayType)):
               (CppiaExpr*)new LengthReference<locThis>(this,"Array",offset);
         }
      }

      if (!replace && type->name==HX_CSTRING("String") && field==HX_CSTRING("length"))
      {
         // This is the offset into the StringData class...
         // TODO - convert into non-wrapped string length
         int offset = (int) offsetof( String, length ) + sizeof(void *);
         replace = object ?
             (CppiaExpr*)new LengthReference<locObj>(this,"String",offset,object):
             (CppiaExpr*)new LengthReference<locThis>(this,"String",offset);
      }



      if (replace)
      {
         replace = replace->link(inModule);
         delete this;
         return replace;
      }

      // It is ok for interfaces to look up members by name - and variables that turn
      //  out to actaully be Dynamic (eg template types)
      // A typed read of a host object's field that its class does not have
      //  would only give null when it ran
      if (!type->isInterface && !type->isDynamic && !forceNamedAccess && !type->cppiaClass &&
            hostLacksField(type->haxeClass, field, false))
      {
         inModule.linkMiss(this, std::string(type->name.c_str()) + "." + field.c_str());
         if (object)
            object = object->link(inModule);
         return new LinkMissExpr(this);
      }

      if (!type->isInterface && !type->isDynamic && !forceNamedAccess)
      {
         CPPIALOG("   GetFieldByLinkage %s (%p %p %p) '%s' fallback\n", type->name.out_str(), object, type->haxeClass.mPtr, type->cppiaClass, field.out_str());
         if (type->cppiaClass)
            type->cppiaClass->dump();
         else
           CPPIALOG(" - is Native class\n");
      }

      CppiaExpr *result = new GetFieldByName(this, fieldId, object, false);
      result = result->link(inModule);
      delete this;
      return result;
   }
};




struct StringVal : public CppiaExprWithValue
{
   int stringId;
   String strVal;

   StringVal(int inId) : stringId(inId)
   {
   }

   ExprType getType() HXCPP_OVERRIDE { return etString; }

   const char *getName() HXCPP_OVERRIDE { return "StringVal"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      strVal = inModule.strings[stringId];
      //CPPIALOG("Linked %d -> %s\n", stringId, strVal.out_str());
      return CppiaExprWithValue::link(inModule);
   }
   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      return strVal;
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE { return ValToInt(strVal); }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE { return ValToFloat(strVal); }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (!value.mPtr)
         value = strVal;
      return value.mPtr;
   }

   void mark(hx::MarkContext *__inCtx) HXCPP_OVERRIDE
   {
      HX_MARK_MEMBER(value);
   }
#ifdef HXCPP_VISIT_ALLOCS
   void visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE
   {
      HX_VISIT_MEMBER(value);
   }
#endif


   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      switch(destType)
      {
         case etObject:
           if (!value.mPtr)
              value = strVal;
           genLoadHeldObject(compiler, inDest, &value.mPtr);
           break;


         case etString:
            if (!isMemoryVal(inDest))
               compiler->setError("Bad String target");
            else
            {
               compiler->move(inDest.as(jtInt),JitVal(strVal.length));
               compiler->move(inDest.as(jtPointer)+StringOffset::Ptr,JitVal((void *)strVal.raw_ptr()));
            }
            break;

         // Where a number is wanted, as only a Dynamic can make it: what the
         //  interpreter gives, ValToInt and ValToFloat of the String
         case etInt:
            compiler->move(inDest.as(jtInt), JitVal(ValToInt(strVal)));
            break;

         case etFloat:
            {
               JitTemp str(compiler, jtString);
               genCode(compiler, str, etString);
               compiler->convert(str, etString, inDest, etFloat);
            }
            break;

         default:
            compiler->setError("Bad String conversion type");
      }
   }
   #endif

};


template<typename T>
struct DataVal : public CppiaExprWithValue
{
   T data;


   DataVal(T inVal) : data(inVal)
   {
   }
   const char *getName() HXCPP_OVERRIDE { return "DataVal"; }

   bool isBoolInt() HXCPP_OVERRIDE { return ExprTypeIsBool<T>::value; }

   ExprType getType() HXCPP_OVERRIDE { return (ExprType)ExprTypeOf<T>::value; }

   bool getConstantInt(int &outValue) HXCPP_OVERRIDE
   {
      if (getType()!=etInt)
         return false;
      outValue = ValToInt(data);
      return true;
   }

   void        runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE {  }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE { return ValToInt(data); }
   Float       runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE { return ValToFloat(data); }
   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE { return ValToString(data); }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (!value.mPtr)
         value = Dynamic(data);
      return value.mPtr;
   }

   #ifdef CPPIA_JIT
   String stringConversion;
   double doubleConversion;

   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      switch(destType)
      {
         case etInt:
            compiler->move(inDest, runInt(0));
            break;
         case etFloat:
            doubleConversion = runFloat(0);
            compiler->move(sJitTemp0, (void *)&doubleConversion);
            compiler->move(inDest, sJitTemp0.star(jtFloat));
            break;
         case etString:
            {
               if (!stringConversion.raw_ptr())
                  stringConversion = runString(0).makePermanent();

               compiler->move(inDest, stringConversion.length);
               compiler->move(inDest+StringOffset::Ptr, (void *)stringConversion.raw_ptr());
               break;
            }
         case etObject:
            // should be by address for gc? or pinned?
            compiler->move(inDest, (void *)runObject(0));
            break;
         default: ;
      }
   }

   // An Int as an immediate, and a number wanted as a Float where genCode keeps it
   JitVal genOperand(CppiaCompiler *compiler, ExprType inType, bool inAcrossCode) HXCPP_OVERRIDE
   {
      if (inType==etInt && getType()==etInt)
         return JitVal(runInt(0));
      if (inType==etFloat && (getType()==etInt || getType()==etFloat))
      {
         doubleConversion = runFloat(0);
         return JitAbsolutePos(&doubleConversion, jtFloat);
      }
      return JitVal();
   }
   #endif
};



struct NullVal : public CppiaExpr
{
   NullVal() { }
   ExprType getType() HXCPP_OVERRIDE { return etObject; }
   const char *getName() HXCPP_OVERRIDE { return "NullVal"; }

   void        runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE {  }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE { return 0; }
   Float       runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE { return 0.0; }
   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE { return null(); }
   hx::Object  *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE { return 0; }


   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest,ExprType destType) HXCPP_OVERRIDE
   {
      compiler->returnNull(inDest, destType);
   }
   #endif

};


#ifdef CPPIA_JIT
static hx::Object * SLJIT_FUNC nativeToArrayKind(hx::Object *inObject, int inType)
{
   TRY_NATIVE
   return toArrayKind(inObject, (ArrayType)inType);
   CATCH_NATIVE
   return 0;
}

// Makes the object in ioObject an array of inType
static void genObjectToArrayKind(CppiaCompiler *compiler, JitReg ioObject, ArrayType inType)
{
   JumpId isNull = compiler->compare(cmpP_ZERO, ioObject.as(jtPointer), (void *)0);
   JumpId isKind = compiler->compare(cmpP_EQUAL, ioObject.star(jtPointer,0), JitVal(getArrayVTable(inType)));
   compiler->callNative( (void *)nativeToArrayKind, ioObject.as(jtPointer), (int)inType );
   compiler->checkException();
   compiler->move(ioObject.as(jtPointer), sJitReturnReg.as(jtPointer));
   compiler->comeFrom(isKind);
   compiler->comeFrom(isNull);
}

void genToArrayKind(CppiaCompiler *compiler, const JitVal &ioSlot, ArrayType inType)
{
   compiler->move(sJitTemp0, ioSlot.as(jtPointer));
   genObjectToArrayKind(compiler, sJitTemp0, inType);
   compiler->move(ioSlot.as(jtPointer), sJitTemp0.as(jtPointer));
}
#endif

// See toArrayOf
struct ArrayOf : public CppiaDynamicExpr
{
   CppiaExpr *value;
   ArrayType type;
   void      *vtable;

   ArrayOf(CppiaExpr *inValue, ArrayType inType) : CppiaDynamicExpr(inValue)
   {
      value = inValue;
      type = inType;
      vtable = getArrayVTable(inType);
   }
   const char *getName() HXCPP_OVERRIDE { return "ArrayOf"; }
   ExprType getType() HXCPP_OVERRIDE { return etObject; }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE { value->runVoid(ctx); }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *result = value->runObject(ctx);
      BCR_CHECK;
      return result && *(void **)result!=vtable ? toArrayKind(result, type) : result;
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (destType!=etObject)
      {
         value->genCode(compiler, inDest, destType);
         return;
      }
      JitReg array = isMemoryVal(inDest) ? sJitTemp0 : JitReg(inDest.reg0, jtPointer);
      value->genCode(compiler, array.as(jtPointer), etObject);
      genObjectToArrayKind(compiler, array, type);
      if (isMemoryVal(inDest))
         compiler->move(inDest.as(jtPointer), array.as(jtPointer));
   }
   #endif
};

CppiaExpr *toArrayOf(CppiaExpr *inValue, ArrayType inType)
{
   if (inType==arrNotArray || inValue->getArrayType()==inType || dynamic_cast<NullVal *>(inValue))
      return inValue;
   return new ArrayOf(inValue, inType);
}


struct PosInfo : public CppiaExprWithValue
{
   int fileId;
   int line;
   int classId;
   int methodId;

   PosInfo(CppiaStream &stream)
   {
      fileId = stream.getStringId();
      line = stream.getInt();
      classId = stream.getStringId();
      methodId = stream.getStringId();
   }
   const char *getName() HXCPP_OVERRIDE { return "PosInfo"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      String clazz = inModule.strings[classId];
      String file = inModule.strings[fileId];
      String method = inModule.strings[methodId];
      value = hx::SourceInfo(file,line,clazz,method);
      return CppiaExprWithValue::link(inModule);
   }


   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      genLoadHeldObject(compiler, inDest, &value.mPtr);
   }
   #endif

};


struct ObjectDef : public CppiaDynamicExpr
{
   int fieldCount;
   std::vector<int> stringIds;
   CppiaModule *data;
   ArrayType arrayType;
   Expressions values;

   ObjectDef(CppiaStream &stream)
   {
      fieldCount = stream.checkCount(stream.getInt());
      data = 0;
      stringIds.resize(fieldCount);
      for(int i=0;i<fieldCount;i++)
         stringIds[i] = stream.getStringId();
      ReadExpressions(values,stream,fieldCount);
   }

   const char *getName() HXCPP_OVERRIDE { return "ObjectDef"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      data = &inModule;
      LinkExpressions(values,inModule);
      return this;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Anon result = hx::Anon_obj::Create();
      for(int i=0;i<fieldCount;i++)
      {
         result->Add(data->strings[stringIds[i]], values[i]->runObject(ctx), false );
         BCR_CHECK;
      }
      return result.mPtr;
   }

   #ifdef CPPIA_JIT
   static hx::Object * SLJIT_FUNC createAnon()
   {
      return hx::Anon_obj::Create().mPtr;
   }

   static void SLJIT_FUNC anonAdd(hx::Anon_obj *inAnon, String *inName, hx::Object *inValue)
   {
      inAnon->Add(*inName, Dynamic(inValue), false );
   }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JitTemp obj(compiler, jtPointer);
      compiler->callNative( (void *)createAnon );
      compiler->move(obj, sJitReturnReg.as(jtPointer) );
      for(int i=0;i<fieldCount;i++)
      {
         values[i]->genCode(compiler, sJitArg2.as(jtPointer), etObject);
         compiler->callNative( (void *)anonAdd, obj, (void *)&data->strings[stringIds[i]],sJitArg2);
      }
      if (destType!=etVoid && destType!=etNull)
         compiler->convert(obj,etObject,inDest,destType);
   }
   #endif
};

struct ArrayDef : public CppiaDynamicExpr
{
   int classId;
   Expressions items;
   ArrayType arrayType;

   ArrayDef(CppiaStream &stream)
   {
      classId = stream.getTypeId();
      ReadExpressions(items,stream);
   }


   const char *getName() HXCPP_OVERRIDE { return "ArrayDef"; }
   ArrayType getArrayType() HXCPP_OVERRIDE { return arrayType; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      TypeData *type = inModule.types[classId];
      arrayType = type->arrayType;
      if (!arrayType)
      {
         CPPIALOG("ArrayDef of non array-type %s\n", type->name.out_str());
         throw "Bad ArrayDef";
      }
      LinkExpressions(items,inModule);
      return this;
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int n = items.size();
      switch(arrayType)
      {
         case arrBool:
            {
            Array<bool> result = Array_obj<bool>::__new(n,n);
            for(int i=0;i<n;i++)
            {
               result->__unsafe_set(i,items[i]->runInt(ctx)!=0);
               BCR_CHECK;
            }
            return result.mPtr;
            }
         case arrUnsignedChar:
            {
            Array<unsigned char> result = Array_obj<unsigned char>::__new(n,n);
            for(int i=0;i<n;i++)
            {
               result->__unsafe_set(i,items[i]->runInt(ctx));
               BCR_CHECK;
            }
            return result.mPtr;
            }
         case arrInt:
            {
            Array<int> result = Array_obj<int>::__new(n,n);
            for(int i=0;i<n;i++)
            {
               result->__unsafe_set(i,items[i]->runInt(ctx));
               BCR_CHECK;
            }
            return result.mPtr;
            }
         case arrFloat:
            {
            Array<Float> result = Array_obj<Float>::__new(n,n);
            for(int i=0;i<n;i++)
            {
               result->__unsafe_set(i,items[i]->runFloat(ctx));
               BCR_CHECK;
            }
            return result.mPtr;
            }
         case arrFloat32:
            {
            Array<float> result = Array_obj<float>::__new(n,n);
            for(int i=0;i<n;i++)
            {
               result->__unsafe_set(i,items[i]->runFloat(ctx));
               BCR_CHECK;
            }
            return result.mPtr;
            }
         case arrString:
            {
            Array<String> result = Array_obj<String>::__new(n,n);
            for(int i=0;i<n;i++)
            {
               result->__unsafe_set(i,items[i]->runString(ctx));

               BCR_CHECK;
            }
            return result.mPtr;
            }
         case arrAny:
            {
            cpp::VirtualArray result = cpp::VirtualArray_obj::__new(n,n);
            for(int i=0;i<n;i++)
            {
               result->init(i,Dynamic(items[i]->runObject(ctx)));
               BCR_CHECK;
            }
            return result.mPtr;
            }
         case arrObject:
            {
            Array<Dynamic> result = Array_obj<Dynamic>::__new(n,n);
            for(int i=0;i<n;i++)
            {
               result->__unsafe_set(i,items[i]->runObject(ctx));
               BCR_CHECK;
            }
            return result.mPtr;
            }
         default:
            return 0;
      }
      return 0;
   }


#ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      int n = items.size();
      switch(arrayType)
      {
         case arrBool:
            compiler->callNative( (void *)createArrayBool, n);
            break;
         case arrUnsignedChar:
            compiler->callNative( (void *)createArrayUChar, n);
            break;
         case arrInt:
            compiler->callNative( (void *)createArrayInt, n);
            break;
         case arrFloat:
            compiler->callNative( (void *)createArrayFloat, n);
            break;
         case arrFloat32:
            compiler->callNative( (void *)createArrayFloat32, n);
            break;
         case arrString:
            compiler->callNative( (void *)createArrayString, n);
            break;
         case arrAny:
            compiler->callNative( (void *)createArrayAny, n);
            break;
         case arrObject:
            compiler->callNative( (void *)createArrayObject, n);
            break;

         default:
            CPPIALOG("unknown array creation\n");
      }
      JitTemp array(compiler, jtPointer);
      compiler->move( array, sJitReturnReg );

      JitTemp arrayPtr(compiler, jtPointer);
      compiler->move( arrayPtr, sJitReturnReg.star() + hx::ArrayBase::baseOffset() );
      for(int i=0;i<n;i++)
      {
         switch(arrayType)
         {
            case arrInt:
               items[i]->genCode(compiler, sJitTemp0, etInt );
               compiler->move(sJitTemp1, arrayPtr);
               compiler->move(sJitTemp1.star(jtInt)+i*sizeof(int), sJitTemp0.as(jtInt));
               break;
            case arrObject:
               items[i]->genCode(compiler, sJitTemp0, etObject );
               compiler->move(sJitTemp1, arrayPtr);
               compiler->move(sJitTemp1.star(jtPointer)+i*sizeof(void *), sJitTemp0.as(jtPointer));
               #ifdef HXCPP_GC_GENERATIONAL
               compiler->move(sJitTemp2, array);
               // Typed, since the barrier cannot move an untyped register
               genWriteBarrier(compiler, sJitTemp2, sJitTemp0.as(jtPointer) );
               #endif
               break;
            case arrBool:
            case arrUnsignedChar:
               items[i]->genCode(compiler, sJitTemp0, etInt );
               compiler->move(sJitTemp1, arrayPtr);
               compiler->move(sJitTemp1.star(jtByte)+i, sJitTemp0);
               break;
            case arrFloat:
               items[i]->genCode(compiler, sJitTempF0, etFloat );
               compiler->move(sJitTemp1, arrayPtr);
               compiler->move(sJitTemp1.star(jtFloat)+i*sizeof(double), sJitTempF0);
               break;
            case arrFloat32:
               items[i]->genCode(compiler, sJitTempF0, etFloat );
               compiler->move(sJitTemp1, arrayPtr);
               compiler->move(sJitTemp1.star(jtFloat32)+i*sizeof(float), sJitTempF0);
               break;

            case arrString:
               {
               JitTemp val(compiler,etString);
               items[i]->genCode(compiler, val, etString );
               compiler->move(sJitTemp1, arrayPtr);
               compiler->move(sJitTemp1.star(jtInt)+i*sizeof(String), val.as(jtInt));
               compiler->move(sJitTemp1.star(jtPointer)+i*sizeof(String)+StringOffset::Ptr, val.as(jtPointer) + StringOffset::Ptr );
               #ifdef HXCPP_GC_GENERATIONAL
               compiler->move(sJitTemp0, array);
               genWriteBarrier(compiler, sJitTemp0, val.as(jtPointer) + StringOffset::Ptr);
               #endif
               }
               break;
            case arrAny:
               {
                  switch(items[i]->getType())
                  {
                     case etInt:
                        items[i]->genCode(compiler, sJitArg2, etInt );
                        if (items[i]->isBoolInt())
                           compiler->callNative((void *)varraySetBool,array,i,sJitArg2.as(jtInt));
                        else
                           compiler->callNative((void *)varraySetInt,array,i,sJitArg2.as(jtInt));
                        break;
                     case etFloat:
                        {
                        JitTemp fval(compiler,etFloat);
                        items[i]->genCode(compiler, fval, etFloat );
                        compiler->callNative((void *)varraySetFloat,array,i,fval);
                        }
                        break;
                     case etString:
                        {
                        JitTemp sval(compiler,etString);
                        items[i]->genCode(compiler, sval, etString );
                        compiler->callNative((void *)varraySetString,array,i,sval);
                        }
                        break;

                     default:
                        items[i]->genCode(compiler, sJitArg2, etObject );
                        compiler->callNative((void *)varraySetObject,array,i,sJitArg2.as(jtPointer));
                        break;
                  }
               }
               break;

            default:
               CPPIALOG("todo other array -init\n");
         }
      }

      compiler->convert(array,etObject, inDest, destType);
   }
   #endif
};


#ifdef CPPIA_JIT
   hx::Object * SLJIT_FUNC getItem(hx::Object *inObj, int inIndex)
   {
      TRY_NATIVE
      return (inObj->__GetItem(inIndex)).mPtr;
      CATCH_NATIVE
      return 0;
   }

   void SLJIT_FUNC incItem(hx::Object *inObj, int inIndex)
   {
   TRY_NATIVE
      inObj->__SetItem( inIndex, inObj->__GetItem(inIndex) + 1 );
   CATCH_NATIVE
}

   void SLJIT_FUNC decItem(hx::Object *inObj, int inIndex)
   {
   TRY_NATIVE
      inObj->__SetItem( inIndex, inObj->__GetItem(inIndex) - 1 );
   CATCH_NATIVE
}

   hx::Object * SLJIT_FUNC preIncItem(hx::Object *inObj, int inIndex)
   {
   TRY_NATIVE
      Dynamic val = inObj->__GetItem(inIndex) +1;
      inObj->__SetItem( inIndex, val );
      return val.mPtr;
   CATCH_NATIVE
   return 0;
}

   hx::Object * SLJIT_FUNC postIncItem(hx::Object *inObj, int inIndex)
   {
   TRY_NATIVE
      Dynamic val = inObj->__GetItem(inIndex);
      inObj->__SetItem( inIndex, val + 1 );
      return val.mPtr;
   CATCH_NATIVE
   return 0;
}

   hx::Object * SLJIT_FUNC setDynamicI(hx::Object *inObj, int inIndex, hx::Object *inValue)
   {
   TRY_NATIVE
      inObj->__SetItem(  inIndex, inValue );
      return inValue;
   CATCH_NATIVE
   return 0;
}



   hx::Object * SLJIT_FUNC preDecItem(hx::Object *inObj, int inIndex)
   {
   TRY_NATIVE
      Dynamic val = inObj->__GetItem(inIndex) - 1;
      inObj->__SetItem( inIndex, val );
      return val.mPtr;
   CATCH_NATIVE
   return 0;
}

   hx::Object * SLJIT_FUNC postDecItem(hx::Object *inObj, int inIndex)
   {
   TRY_NATIVE
      Dynamic val = inObj->__GetItem(inIndex);
      inObj->__SetItem( inIndex, val -  1 );
      return val.mPtr;
   CATCH_NATIVE
   return 0;
}

   struct DynIndexArgs
   {
      JitMultiArg index;
      JitMultiArg lvalue;
      JitMultiArg rvalue;
   };



   #define DynIndexFunc(name, OP) \
      hx::Object * SLJIT_FUNC name(hx::Object *inObj, DynIndexArgs *args) \
      { \
         TRY_NATIVE \
         Dynamic result = Dynamic(args->lvalue.obj) OP ; \
         inObj->__SetItem( args->index.ival, result); \
         return result.mPtr; \
         CATCH_NATIVE \
         return 0; \
      }

   #define DynIndexIntFunc(name, OP) \
      hx::Object * SLJIT_FUNC name(hx::Object *inObj, DynIndexArgs *args) \
      { \
         TRY_NATIVE \
         Dynamic result = ((int)Dynamic(args->lvalue.obj)) OP ; \
         inObj->__SetItem( args->index.ival, result); \
         return result.mPtr; \
         CATCH_NATIVE \
         return 0; \
      }


   template<bool KNOWN_NUMBER>
   hx::Object * SLJIT_FUNC dynAdd(hx::Object *inObj, DynIndexArgs *args)
   {
      TRY_NATIVE
      Dynamic result = addDynamics(Dynamic(args->lvalue.obj), Dynamic(args->rvalue.obj), KNOWN_NUMBER);
      inObj->__SetItem( args->index.ival, result);
      return result.mPtr;
      CATCH_NATIVE
      return 0;
   }
   DynIndexFunc(dynMult, * args->rvalue.dval );
   DynIndexFunc(dynDiv, / args->rvalue.dval );
   DynIndexFunc(dynSub, - args->rvalue.dval );

   hx::Object * SLJIT_FUNC dynMod(hx::Object *inObj, DynIndexArgs *args)
   {
   TRY_NATIVE
      Dynamic result = hx::Mod( Dynamic(args->lvalue.obj), args->rvalue.dval );
      inObj->__SetItem( args->index.ival, result);
      return result.mPtr;
   CATCH_NATIVE
   return 0;
}

   DynIndexIntFunc(dynAnd, & args->rvalue.ival );
   DynIndexIntFunc(dynOr, | args->rvalue.ival );
   DynIndexIntFunc(dynXOr, ^ args->rvalue.ival );
   DynIndexIntFunc(dynShl, << args->rvalue.ival );
   DynIndexIntFunc(dynShr, >> args->rvalue.ival );

   hx::Object * SLJIT_FUNC dynUShr(hx::Object *inObj, DynIndexArgs *args)
   {
   TRY_NATIVE
      Dynamic result = hx::UShr( Dynamic(args->lvalue.obj), args->rvalue.ival );
      inObj->__SetItem( args->index.ival, result);
      return result.mPtr;
   CATCH_NATIVE
   return 0;
}


#endif



struct DynamicArrayI : public CppiaDynamicExpr
{
   CppiaExpr *object;
   CppiaExpr *index;
   CppiaExpr *value;
   AssignOp  assign;
   CrementOp crement;

   DynamicArrayI(CppiaExpr *inSrc, CppiaExpr *inObj, CppiaExpr *inI)
     : CppiaDynamicExpr(inSrc)
   {
      object = inObj;
      index = inI;
      value = 0;
      assign = aoNone;
      crement = coNone;
   }
   const char *getName() HXCPP_OVERRIDE { return "DynamicArrayI"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      object = object->link(inModule);
      index = index->link(inModule);
      return this;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *obj = object->runObject(ctx);
      BCR_CHECK;
      CPPIA_CHECK(obj);
      int i = index->runInt(ctx);
      BCR_CHECK;
      if (crement==coNone && assign==aoNone)
      {
         return obj->__GetItem(i).mPtr;
      }

      if (crement!=coNone)
      {
         Dynamic val0 = obj->__GetItem(i);
         Dynamic val1 = val0 + (crement<=coPostInc ? 1 : -1);
         obj->__SetItem(i, val1);
         return crement & coPostInc ? val0.mPtr : val1.mPtr;
      }
      if (assign == aoSet)
      {
         hx::Object *val = value->runObject(ctx);
         BCR_CHECK;
         return obj->__SetItem(i, val).mPtr;
      }

      Dynamic val0 = obj->__GetItem(i);
      Dynamic val1;

      switch(assign)
      {
         case aoAdd: val1 = addDynamics(val0, value->runObject(ctx), isKnownNumber(value)); break;
         case aoMult: val1 = val0 * value->runFloat(ctx); break;
         case aoDiv: val1 = val0 / value->runFloat(ctx); break;
         case aoSub: val1 = val0 - value->runFloat(ctx); break;
         case aoAnd: val1 = (int)val0 & value->runInt(ctx); break;
         case aoOr: val1 = (int)val0 | value->runInt(ctx); break;
         case aoXOr: val1 = (int)val0 ^ value->runInt(ctx); break;
         case aoShl: val1 = (int)val0 << value->runInt(ctx); break;
         case aoShr: val1 = (int)val0 >> value->runInt(ctx); break;
         case aoUShr: val1 = hx::UShr((int)val0,value->runInt(ctx)); break;
         case aoMod: val1 = hx::Mod(val0 ,value->runFloat(ctx)); break;
         default: ;
      }
      BCR_CHECK;
      obj->__SetItem(i,val1);
      return val1.mPtr;
   }
   CppiaExpr  *makeSetter(AssignOp op,CppiaExpr *inValue) HXCPP_OVERRIDE
   {
      assign = op;
      value = inValue;
      return this;
   }
   CppiaExpr  *makeCrement(CrementOp inOp) HXCPP_OVERRIDE
   {
      crement = inOp;
      return this;
   }
   #ifdef CPPIA_JIT

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JitTemp obj(compiler,jtPointer);
      object->genCode(compiler, obj, etObject);
      genNullReferenceExceptionCheck(compiler, obj);

      if (crement==coNone && assign==aoNone)
      {
         index->genCode(compiler, sJitTemp1, etInt);
         compiler->callNative( (void *)getItem, obj, sJitTemp1.as(jtInt) );
         compiler->checkException();
         compiler->convertReturnReg(etObject, inDest, destType);
         return;
      }
      if (crement!=coNone)
      {
         index->genCode(compiler, sJitTemp1, etInt);
         if (destType==etVoid || destType==etNull)
         {
            compiler->callNative( crement==coPostInc || crement==coPreInc ? (void *)incItem : (void *)decItem,
               obj, sJitTemp1.as(jtInt) );
            compiler->checkException();
         }
         else
         {
            void *func = 0;
            switch(crement)
            {
               case coPostInc: func=(void *)postIncItem; break;
               case coPreInc: func=(void *)preIncItem; break;
               case coPostDec: func=(void *)postDecItem; break;
               case coPreDec: func=(void *)preDecItem; break;
               default: ;
            }
            if (!func)
               throw "Bad crement in DynamicArrayI";

            compiler->callNative( func, obj, sJitTemp1.as(jtInt) );
            compiler->checkException();
            compiler->convertReturnReg(etObject, inDest, destType );
         }
         return;
      }

      if (assign==aoSet)
      {
         JitTemp idx(compiler,jtInt);
         index->genCode(compiler, idx, etInt);

         value->genCode(compiler, sJitTemp2, etObject);
         compiler->callNative( (void *)setDynamicI, obj, idx, sJitTemp2);
         compiler->checkException();
         compiler->convertReturnReg(etObject, inDest, destType );
         return;
      }


      JitMultiArgs argsBuf(compiler, 3);

      index->genCode(compiler, sJitTemp1, etInt);

      compiler->move(argsBuf.arg(0,etInt), sJitTemp1);

      compiler->callNative( (void *)getItem, obj, sJitTemp1.as(jtInt) );
      compiler->checkException();

      compiler->move( argsBuf.arg(1,jtPointer), sJitReturnReg.as(jtPointer));

      ExprType type = etInt;
      void *func = 0;

      switch(assign)
      {
         case aoAdd:
            func = isKnownNumber(value) ? (void *)dynAdd<true> : (void *)dynAdd<false>;
            type = etObject;
            break;

         case aoMult: func = (void *)dynMult; type = etFloat; break;
         case aoDiv: func = (void *)dynDiv; type = etFloat; break;
         case aoSub: func = (void *)dynSub; type = etFloat; break;
         case aoMod: func = (void *)dynMod; type = etFloat; break;

         case aoAnd: func = (void *)dynAnd; break;
         case aoOr: func = (void *)dynOr; break;
         case aoXOr: func = (void *)dynXOr; break;
         case aoShl: func = (void *)dynShl; break;
         case aoShr: func = (void *)dynShr; break;
         case aoUShr: func = (void *)dynUShr; break;
         default: ;
      }

      if (type==etFloat)
         value->genCode(compiler, argsBuf.arg(2,jtFloat), etFloat);
      else if (type==etInt)
         value->genCode(compiler, argsBuf.arg(2,jtInt), etInt);
      else
         value->genCode(compiler, argsBuf.arg(2,jtPointer), etObject);

      if (!func)
         throw "Bad set in DynamicArrayI";
      compiler->callNative( func, obj, argsBuf );
      compiler->checkException();

      compiler->convertReturnReg(etObject, inDest, destType);
   }
   #endif
};



struct ArrayAccessI : public CppiaDynamicExpr
{
   CppiaExpr *object;
   CppiaExpr *index;
   CppiaExpr *value;

   int            classId;
   ScriptFunction __get;
   ScriptFunction __set;
   ExprType  accessType;

   AssignOp  assign;
   CrementOp crement;

   ArrayAccessI(CppiaExpr *inSrc, int inClassId, CppiaExpr *inObj, CppiaExpr *inI)
     : CppiaDynamicExpr(inSrc)
   {
      object = inObj;
      index = inI;
      value = 0;
      assign = aoNone;
      crement = coNone;
      classId = inClassId;
      __get = 0;
      __set = 0;
   }

   const char *getName() HXCPP_OVERRIDE { return "ArrayAccessI"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (object)
         object = object->link(inModule);


      index = index->link(inModule);

      TypeData *type = inModule.types[classId];
      if (type->cppiaClass)
         throw "ArrayAccess interface can't be implemented in cppia";
      if (!type->haxeBase)
         throw "ArrayAccess needs a host class with __get and __set";

      __get = type->haxeBase->findFunction("__get");
      if (!__get.execute)
      {
         CPPIALOG("Class %s missing __get\n", type->name.out_str());
         throw "Bad array access - __get";
      }
      __set = type->haxeBase->findFunction("__set");
      if (!__set.execute)
      {
         CPPIALOG("Class %s missing __set\n", type->name.out_str());
         throw "Bad array access - __set";
      }

      if (__get.signature[1]!='i' || __set.signature[1]!='i')
         throw "__get/__set should take an int";

      if (__get.signature[0]!=__set.signature[2])
         throw "Mismatch __get/__set array access";

      switch(__get.signature[0])
      {
         case sigBool:
         case sigInt:
              accessType = etInt; break;
         case sigFloat: accessType = etFloat; break;
         case sigString: accessType = etString; break;
         case sigObject: accessType = etObject; break;
         default: throw "Bad signature on __get";
      }

      if (value)
         value = value->link(inModule);

      DBGLOG("Created ARRAYI wrapper %s %d %s / %s\n", type->name.out_str(), accessType, __get.signature, __set.signature);

      return this;
   }

   template<typename T>
   void setResult(CppiaCtx *ctx,T &outValue)
   {
      #ifdef DEBUG_RETURN_TYPE
      gLastRet = accessType;
      #endif
      if (sizeof(outValue)>0)
      {
         if (accessType == etInt)
            SetVal(outValue,ctx->getInt());
         else if (accessType == etFloat)
            SetVal(outValue,ctx->getFloat());
         else if (accessType == etString)
            SetVal(outValue,ctx->getString());
         else if (accessType == etObject)
            SetVal(outValue,ctx->getObject());
      }
   }


   Dynamic callGet(CppiaCtx *ctx, hx::Object *obj, int i)
   {
      unsigned char *pointer = ctx->pointer;
      ctx->pushObject(obj);
      ctx->pushInt(i);
      AutoStack a(ctx,pointer);
      __get.execute(ctx);
      Dynamic result;
      setResult(ctx,result);
      return result;
   }

   void callSet(CppiaCtx *ctx, hx::Object *obj, int i, const Dynamic &inValue)
   {
      unsigned char *pointer = ctx->pointer;
      ctx->pushObject(obj);
      ctx->pushInt(i);
      if (accessType == etInt)
         ctx->pushInt(inValue);
      else if (accessType == etFloat)
         ctx->pushFloat(inValue);
      else if (accessType == etString)
         ctx->pushString(inValue.mPtr ? inValue.mPtr->toString() : String());
      else
         ctx->pushObject(inValue.mPtr);
      AutoStack a(ctx,pointer);
      __set.execute(ctx);
   }

   // The value a compound assignment or increment stores
   Dynamic update(const Dynamic &before, const Dynamic &inValue)
   {
      if (crement!=coNone)
         return before + (crement==coPreInc || crement==coPostInc ? 1 : -1);
      switch(assign)
      {
         case aoAdd: return addDynamics(before, inValue, isKnownNumber(value));
         case aoMult: return before * (Float)inValue;
         case aoDiv: return before / (Float)inValue;
         case aoSub: return before - (Float)inValue;
         case aoAnd: return (int)before & (int)inValue;
         case aoOr: return (int)before | (int)inValue;
         case aoXOr: return (int)before ^ (int)inValue;
         case aoShl: return (int)before << (int)inValue;
         case aoShr: return (int)before >> (int)inValue;
         case aoUShr: return hx::UShr((int)before,(int)inValue);
         case aoMod: return hx::Mod(before,(Float)inValue);
         default: return inValue;
      }
   }

   template<typename T>
   void run(CppiaCtx *ctx,T &outValue)
   {
      unsigned char *pointer = ctx->pointer;
      unsigned char *frame = ctx->frame;

      hx::Object *obj = object ? object->runObject(ctx) : ctx->getThis(false);

      BCR_VCHECK;
      CPPIA_CHECK(obj);
      int i = index->runInt(ctx);
      BCR_VCHECK;

      if (crement==coNone && (assign==aoNone || assign==aoSet) )
      {
         unsigned char *pointer = ctx->pointer;

         if (assign==aoSet)
         {
            if (accessType == etInt)
            {
               int val = value->runInt(ctx);
               BCR_VCHECK;
               ctx->pushObject(obj);
               ctx->pushInt(i);
               ctx->pushInt(val);
            }
            else if (accessType == etFloat)
            {
               Float val = value->runFloat(ctx);
               BCR_VCHECK;
               ctx->pushObject(obj);
               ctx->pushInt(i);
               ctx->pushFloat(val);
            }
            else if (accessType == etString)
            {
               String val = value->runString(ctx);
               BCR_VCHECK;
               ctx->pushObject(obj);
               ctx->pushInt(i);
               ctx->pushString(val);
            }
            else if (accessType == etObject)
            {
               hx::Object *val = value->runObject(ctx);
               BCR_VCHECK;
               ctx->pushObject(obj);
               ctx->pushInt(i);
               ctx->pushObject(val);
            }

            AutoStack a(ctx,pointer);
            __set.execute(ctx);
            BCR_VCHECK;
            setResult(ctx,outValue);
         }
         else
         {
            ctx->pushObject(obj);
            ctx->pushInt(i);

            AutoStack a(ctx,pointer);
            // The getter was linked and validated but never invoked, so
            // setResult read the raw argument frame back as the "result"
            __get.execute(ctx);
            BCR_VCHECK;
            setResult(ctx,outValue);
         }

         return;
      }

      // Compound assignment and increments: read with __get, combine, write with __set
      Dynamic before = callGet(ctx,obj,i);
      BCR_VCHECK;
      Dynamic operand;
      if (crement==coNone)
      {
         operand = value->runObject(ctx);
         BCR_VCHECK;
      }
      Dynamic after = update(before,operand);
      callSet(ctx,obj,i,after);
      BCR_VCHECK;
      SetVal(outValue, crement==coPostInc || crement==coPostDec ? before : after);
   }

   CppiaExpr  *makeSetter(AssignOp op,CppiaExpr *inValue) HXCPP_OVERRIDE
   {
      assign = op;
      value = inValue;
      return this;
   }
   CppiaExpr  *makeCrement(CrementOp inOp) HXCPP_OVERRIDE
   {
      crement = inOp;
      return this;
   }

   #ifdef CPPIA_JIT
   // args: this expression, the object, the index, the operand, the value read
   static hx::Object * SLJIT_FUNC jitGet(JitMultiArg *args)
   {
      TRY_NATIVE
      ArrayAccessI *expr = (ArrayAccessI *)JitArg(args,0).obj;
      return expr->callGet(CppiaCtx::getCurrent(), JitArg(args,1).obj, JitArg(args,2).ival).mPtr;
      CATCH_NATIVE
      return 0;
   }

   static hx::Object * SLJIT_FUNC jitSet(JitMultiArg *args)
   {
   TRY_NATIVE
      ArrayAccessI *expr = (ArrayAccessI *)JitArg(args,0).obj;
      expr->callSet(CppiaCtx::getCurrent(), JitArg(args,1).obj, JitArg(args,2).ival, JitArg(args,3).obj);
      return JitArg(args,3).obj;
   CATCH_NATIVE
   return 0;
}

   static hx::Object * SLJIT_FUNC jitUpdate(JitMultiArg *args)
   {
   TRY_NATIVE
      ArrayAccessI *expr = (ArrayAccessI *)JitArg(args,0).obj;
      Dynamic before = JitArg(args,4).obj;
      Dynamic after = expr->update(before, JitArg(args,3).obj);
      expr->callSet(CppiaCtx::getCurrent(), JitArg(args,1).obj, JitArg(args,2).ival, after);
      return expr->crement==coPostInc || expr->crement==coPostDec ? before.mPtr : after.mPtr;
   CATCH_NATIVE
   return 0;
}

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JitMultiArgs args(compiler, 5);
      compiler->move(args.arg(0,jtPointer), JitVal((void *)this));
      if (object)
         object->genCode(compiler, args.arg(1,jtPointer), etObject);
      else
         compiler->move(args.arg(1,jtPointer), JitFramePos(0,jtPointer));
      genNullReferenceExceptionCheck(compiler, args.arg(1,jtPointer));
      index->genCode(compiler, args.arg(2,jtInt), etInt);

      if (crement==coNone && assign==aoNone)
      {
         compiler->callNative((void *)jitGet, args);
         compiler->checkException();
      }
      else if (crement==coNone && assign==aoSet)
      {
         value->genCode(compiler, args.arg(3,jtPointer), etObject);
         compiler->callNative((void *)jitSet, args);
         compiler->checkException();
      }
      else
      {
         compiler->callNative((void *)jitGet, args);
         compiler->checkException();
         compiler->move(args.arg(4,jtPointer), sJitReturnReg.as(jtPointer));
         if (crement==coNone)
            value->genCode(compiler, args.arg(3,jtPointer), etObject);
         else
            compiler->move(args.arg(3,jtPointer), JitVal((void *)0));
         compiler->callNative((void *)jitUpdate, args);
         compiler->checkException();
      }

      if (destType!=etVoid && destType!=etNull)
         compiler->convertReturnReg(etObject, inDest, destType);
   }
   #endif

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
      { null val; run(ctx,val); BCR_VCHECK; }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
      { int val; run(ctx,val); BCR_CHECK; return val; }

   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
      { Float val; run(ctx,val); BCR_CHECK; return val; }

   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE
      { String val; run(ctx,val); BCR_CHECK; return val; }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
      { Dynamic val; run(ctx,val); BCR_CHECK; return val.mPtr; }
};


struct ArrayIExpr : public CppiaExpr
{
   int       classId;
   CppiaExpr *thisExpr;
   CppiaExpr *iExpr;
   CppiaExpr *value;
   CrementOp crementOp;
   AssignOp  assignOp;


   ArrayIExpr(CppiaStream &stream)
   {
      classId = stream.getTypeId();
      thisExpr = createCppiaExpr(stream);
      iExpr = createCppiaExpr(stream);
      value = 0;
      crementOp = coNone;
      assignOp = aoNone;
   }

   const char *getName() HXCPP_OVERRIDE { return "ArrayIExpr"; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      TypeData *type = inModule.types[classId];

      CppiaExpr *replace = 0;

      if (type->name==HX_CSTRING("Dynamic"))
      {
         replace = new DynamicArrayI(this, thisExpr, iExpr);
      }
      else
      {
         if (!type->arrayType)
         {
            replace = new ArrayAccessI(this,classId, thisExpr, iExpr);
         }
         else
         {
            Expressions val;
            val.push_back(iExpr);
            replace = createArrayBuiltin(this, type->arrayType, thisExpr, HX_CSTRING("__get"), val);
         }
      }
      replace = replace->link(inModule);

      delete this;
      return replace;
   }

};





struct EnumIExpr : public CppiaDynamicExpr
{
   CppiaExpr *object;
   int       index;
   int       classId;
   // Whether link bounded index by the enum's constructors


   EnumIExpr(CppiaStream &stream)
   {
      classId = stream.getTypeId();
      index = stream.getInt();
      object = createCppiaExpr(stream);
   }

   const char *getName() HXCPP_OVERRIDE { return "EnumIExpr"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      // An index from the file read past the enum value. A script enum's
      //  largest constructor bounds it here; the interpreter and the JIT
      //  also check the value's own count when they read
      if (index<0)
         throw "Bad enum index";
      CppiaClassInfo *info = inModule.types[classId]->cppiaClass;
      if (info && info->isEnum && index>=info->mostEnumArgs())
         throw "Bad enum index";
      object = object->link(inModule);
      return this;
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *obj = object->runObject(ctx);
      BCR_CHECK;
      EnumBase_obj *value = static_cast<EnumBase_obj *>(obj);
      if (index>=value->_hx_getParamCount())
         return 0;
      return value->_hx_getParamI(index).mPtr;
   }

   #ifdef CPPIA_JIT
   static hx::Object * SLJIT_FUNC paramChecked(hx::Object *inValue, int inIndex)
   {
      EnumBase_obj *value = static_cast<EnumBase_obj *>(inValue);
      if (!value || inIndex>=value->_hx_getParamCount())
         return 0;
      return value->_hx_getParamI(inIndex).mPtr;
   }

   // Where an enum value keeps its parameter count, which is protected
   struct CountOf : public EnumBase_obj
   {
      static int offset() { return (int)offsetof(CountOf, mFixedFields); }
   };

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      object->genCode(compiler, sJitTemp0, etObject);
      int offset = sizeof( EnumBase_obj ) + index*sizeof(cpp::Variant);
      {
         // The value's own count bounds the read, as in the interpreter: a
         //  host enum's constructors are not known here, Haxe types most reads
         //  as Dynamic, and a script enum's largest constructor can have more
         //  parameters than this value. The usual read stays inline: only a
         //  null value or an index past its count takes the call
         JumpId isNull = compiler->compare(cmpP_ZERO, sJitTemp0.as(jtPointer), (void *)0);
         JumpId past = compiler->compare(cmpI_SIG_LESS_EQUAL, sJitTemp0.star(jtInt, CountOf::offset()), JitVal(index));
         compiler->genVariantValueTemp0(offset, inDest, destType);
         JumpId done = compiler->jump();
         compiler->comeFrom(isNull);
         compiler->comeFrom(past);
         compiler->callNative( (void *)paramChecked, sJitTemp0.as(jtPointer), JitVal(index) );
         compiler->convertReturnReg(etObject, inDest, destType);
         compiler->comeFrom(done);
      }
   }
   #endif
};


struct VarDecl : public CppiaVoidExpr
{
   CppiaStackVar var;
   CppiaExpr *init;

   VarDecl(CppiaStream &stream,bool inInit)
   {
      var.fromStream(stream);
      init = 0;
      if (inInit)
      {
         int t = stream.getInt();
         init = createCppiaExpr(stream);
         init->haxeTypeId = t;
      }
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (init)
      {
         switch(var.expressionType)
         {
            case etInt: *(int *)(ctx->frame+var.stackPos) = init->runInt(ctx); break;
            case etFloat: SetFloatAligned(ctx->frame+var.stackPos,init->runFloat(ctx)); break;
            case etString: CppiaCtx::setSlot(ctx->frame+var.stackPos, init->runString(ctx)); break;
            case etObject: CppiaCtx::setSlot(ctx->frame+var.stackPos, init->runObject(ctx)); break;
            case etVoid:
            case etNull:
               break;
          }
      }
   }

   const char *getName() HXCPP_OVERRIDE { return "VarDecl"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      var.link(inModule);
      init = init ? init->link(inModule) : 0;
      // A declaration writes the variable once, without a value too, which
      //  makes it null. A function literal makes a closure of that function
      var.writes++;
      if (init && var.expressionType==etObject)
      {
         var.literal = dynamic_cast<ScriptCallable *>(init);
         init = toArrayOf(init, var.type->arrayType);
      }
      return this;
   }



   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      // An Int or Float local can be in a register
      if (var.expressionType==etInt || var.expressionType==etFloat)
      {
         JitVal reg = compiler->local(var.stackPos, getJitType(var.expressionType), true);
         if (reg.position==jposRegister)
         {
            if (init)
               init->genCode(compiler, reg, var.expressionType );
            else
               compiler->returnNull(reg, var.expressionType);
            return;
         }
      }

      JitFramePos pos(var.stackPos,var.expressionType);
      if (init)
      {
         switch(var.expressionType)
         {
            case etInt: case etFloat: case etString: case etObject:
               init->genCode(compiler, pos, var.expressionType );
               break;
            default: ;
         }
      }
      else
      {
         switch(var.expressionType)
         {
            case etInt:
               compiler->move(pos.as(jtInt), (int)0);
               break;
            case etFloat:
               if (sizeof(void *)==8)
               {
                  compiler->move(pos.as(jtPointer), (void *)0);
               }
               else
               {
                  compiler->move(pos.as(jtInt), (int)0);
                  compiler->move(pos.as(jtInt)+StringOffset::Ptr, (int)0);
               }
               break;
            case etString:
               compiler->move(pos.as(jtInt), (int)0);
               compiler->move(pos.as(jtPointer)+StringOffset::Ptr, (void *)0);
               break;
            case etObject:
               compiler->move(pos.as(jtPointer), (void *)0);
               break;

            default: ;
         }
      }
   }
   #endif


};

struct TVars : public CppiaVoidExpr
{
   Expressions vars;

   TVars(CppiaStream &stream)
   {
      int count = stream.checkCount(stream.getInt());
      vars.resize(count);
      for(int i=0;i<count;i++)
      {
         std::string tok = stream.getToken();
         if (tok=="VARDECL")
            vars[i] = new VarDecl(stream,false);
         else if (tok=="VARDECLI")
            vars[i] = new VarDecl(stream,true);
         else
            throw "Bad var decl";
      }
   }
   const char *getName() HXCPP_OVERRIDE { return "TVars"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      LinkExpressions(vars,inModule);
      return this;
   }

   // By index: a file can declare no vars, and vars[0] of an empty vector is
   //  undefined behaviour, which checked library builds trap
   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      for(size_t v=0; v<vars.size() && !ctx->breakContReturn && !ctx->exception; v++)
         vars[v]->runVoid(ctx);
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      for(int v=0;v<vars.size();v++)
         vars[v]->genCode(compiler, JitVal(), etVoid );
   }
   #endif
};

struct ForExpr : public CppiaVoidExpr
{
   CppiaStackVar var;
   CppiaExpr *init;
   CppiaExpr *loop;


   ForExpr(CppiaStream &stream)
   {
      var.fromStream(stream);
      init = createCppiaExpr(stream);
      loop = createCppiaExpr(stream);
   }

   const char *getName() HXCPP_OVERRIDE { return "ForExpr"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      var.link(inModule);
      init = init->link(inModule);
      loop = loop->link(inModule);
      return this;
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      hx::Object *iterator = init->runObject(ctx);
      CPPIA_CHECK(iterator);
      BCR_VCHECK;
      Dynamic  hasNext = iterator->__Field(HX_CSTRING("hasNext"),HX_PROP_DYNAMIC);
      BCR_VCHECK;
      CPPIA_CHECK(hasNext.mPtr);
      Dynamic  getNext = iterator->__Field(HX_CSTRING("next"),HX_PROP_DYNAMIC);
      BCR_VCHECK;
      CPPIA_CHECK(getNext.mPtr);

      while(hasNext())
      {
         if (ctx->exception)
            return;
         var.set(ctx,getNext());
         if (ctx->exception)
            return;
         loop->runVoid(ctx);
         if (ctx->exception)
            return;

         if (ctx->breakContReturn)
         {
            if (ctx->breakContReturn & (bcrBreak|bcrReturn))
               break;
            // clear Continue
            ctx->breakContReturn = 0;
         }
      }
   }
};

struct WhileExpr : public CppiaVoidExpr
{
   bool      isWhileDo;
   CppiaExpr *condition;
   CppiaExpr *loop;


   WhileExpr(CppiaStream &stream)
   {
      isWhileDo = stream.getInt();
      condition = createCppiaExpr(stream);
      loop = createCppiaExpr(stream);
   }

   const char *getName() HXCPP_OVERRIDE { return "WhileExpr"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      condition = condition->link(inModule);
      loop = loop->link(inModule);
      return this;
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (isWhileDo && !condition->runInt(ctx))
         return;

      BCR_VCHECK;

      while(true)
      {
         loop->runVoid(ctx);

         if (ctx->exception)
            break;

         if (ctx->breakContReturn)
         {
            if (ctx->breakContReturn & (bcrBreak|bcrReturn))
               break;
            // clear Continue
            ctx->breakContReturn = 0;
         }

         if (!condition->runInt(ctx) || ctx->breakContReturn || ctx->exception)
            break;
      }
      ctx->breakContReturn &= ~bcrLoop;
   }
   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      compiler->beginLoop();
      LabelId oldCont = compiler->setContinuePos( compiler->addLabel() );
      QuickVec<JumpId> oldBreaks;
      compiler->swapBreakList(oldBreaks);

      JumpId skipCondition;
      if (!isWhileDo)
         skipCondition = compiler->jump();

      JumpId start = condition->genCompare(compiler,true);

      if (!isWhileDo)
         compiler->comeFrom(skipCondition);

      LabelId body = compiler->addLabel();

      loop->genCode(compiler, JitVal(), etVoid);

      condition->genCompare(compiler,false,body);

      compiler->comeFrom(start);
      compiler->setBreakTarget();

      compiler->setContinuePos(oldCont);
      compiler->swapBreakList(oldBreaks);
      compiler->endLoop();
   }
   #endif
};

struct SwitchExpr : public CppiaExpr
{
   struct Case
   {
      Expressions conditions;
      CppiaExpr   *body;
   };
   int       caseCount;
   CppiaExpr *condition;
   std::vector<Case> cases;
   CppiaExpr *defaultCase;
   // Constant dispatch - when every case condition is a literal int, the
   // body is found with one hash probe instead of re-running every
   // condition expression linearly
   std::unordered_map<int,CppiaExpr *> constIntCases;
   bool useConstIntCases;
   ValueTypeOf valueType;



   SwitchExpr(CppiaStream &stream)
   {
      useConstIntCases = false;
      caseCount = stream.checkCount(stream.getInt());
      bool hasDefault = stream.getInt();
      condition = createCppiaExpr(stream);
      cases.resize(caseCount);
      for(int i=0;i<caseCount;i++)
      {
         int count = stream.getInt();
         ReadExpressions(cases[i].conditions,stream,count);
         cases[i].body = createCppiaExpr(stream);
      }
      defaultCase = hasDefault ? createCppiaExpr(stream) : 0;
   }

   const char *getName() HXCPP_OVERRIDE { return "SwitchExpr"; }
   ExprType getType() HXCPP_OVERRIDE { return valueType.type; }
   bool isBoolInt() HXCPP_OVERRIDE { return valueType.isBool; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      condition = condition->link(inModule);
      for(int i=0;i<caseCount;i++)
      {
         LinkExpressions(cases[i].conditions,inModule);
         cases[i].body = cases[i].body->link(inModule);
      }
      if (defaultCase)
         defaultCase = defaultCase->link(inModule);

      // A switch used as a value has the type its bodies give. Without a
      //  default, one that matches no case gives 0 or null by how it is read,
      //  so it stays an Object, as an if without an else does
      if (defaultCase)
      {
         for(int i=0;i<caseCount;i++)
            valueType.add(cases[i].body);
         valueType.add(defaultCase);
      }

      // Also worthwhile for float conditions (eg, the int-typed OpMod
      // reports etFloat) - an exact int-equality check keeps the float
      // comparison semantics
      ExprType condType = condition->getType();
      if (condType==etInt || condType==etFloat)
      {
         useConstIntCases = true;
         for(int i=0;i<caseCount && useConstIntCases;i++)
            for(int j=0;j<cases[i].conditions.size() && useConstIntCases;j++)
            {
               int val = 0;
               if (cases[i].conditions[j]->getConstantInt(val))
                  // insert() keeps the first entry, matching the
                  // first-match-wins order of the linear scan
                  constIntCases.insert( std::make_pair(val,cases[i].body) );
               else
                  useConstIntCases = false;
            }
         if (!useConstIntCases)
            constIntCases.clear();
      }
      return this;
   }

   // A Dynamic value and one of its cases, as compiled code compares them: with a
   //  String as text, with anything else as the == of a script does. Dynamic's
   //  own == reads either side as a number when the other is one, so "1" and
   //  true took the case of 1, and false that of any text
   static bool isCase(const Dynamic &inValue, const Dynamic &inCase, bool inText)
   {
      return inText ? inValue==inCase.Cast<String>() : hx::IsEq(inValue,inCase);
   }

   CppiaExpr *getObjectBody(CppiaCtx *ctx)
   {
      Dynamic value;
      runValue(value,ctx,condition);
      for(int i=0;i<caseCount;i++)
      {
         Case &c = cases[i];
         for(int j=0;j<c.conditions.size();j++)
         {
            Dynamic caseVal;
            runValue(caseVal,ctx,c.conditions[j]);
            if (isCase(value,caseVal,c.conditions[j]->getType()==etString))
               return c.body;
         }
      }
      return defaultCase;
   }

   template<typename T>
   CppiaExpr *TGetBody(CppiaCtx *ctx)
   {
      T value;
      runValue(value,ctx,condition);
      for(int i=0;i<caseCount;i++)
      {
         Case &c = cases[i];
         for(int j=0;j<c.conditions.size();j++)
         {
            T caseVal;
            runValue(caseVal,ctx,c.conditions[j]);
            if (value==caseVal)
               return c.body;
         }
      }
      return defaultCase;
   }


   CppiaExpr *getBody(CppiaCtx *ctx)
   {
      switch(condition->getType())
      {
         case etInt :
             if (useConstIntCases)
             {
                std::unordered_map<int,CppiaExpr *>::iterator match =
                   constIntCases.find( condition->runInt(ctx) );
                return match!=constIntCases.end() ? match->second : defaultCase;
             }
             return TGetBody<int>(ctx);
         case etString : return TGetBody<String>(ctx);
         case etFloat :
             if (useConstIntCases)
             {
                // The cases are all int constants, so only an exactly
                // integral value can match one (NaN matches nothing)
                Float fval = condition->runFloat(ctx);
                int ival = (int)fval;
                if ( fval==(Float)ival )
                {
                   std::unordered_map<int,CppiaExpr *>::iterator match =
                      constIntCases.find(ival);
                   return match!=constIntCases.end() ? match->second : defaultCase;
                }
                return defaultCase;
             }
             return TGetBody<Float>(ctx);
         // Enum
         case etObject : return getObjectBody(ctx);
         default: ;
      }

     return defaultCase;
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      CppiaExpr *body = getBody(ctx);
      BCR_VCHECK;
      if (body)
         body->runVoid(ctx);
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      CppiaExpr *body = getBody(ctx);
      BCR_CHECK;
      if (body)
         return body->runInt(ctx);
      return 0;
   }

   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      CppiaExpr *body = getBody(ctx);
      BCR_CHECK;
      if (body)
         return body->runFloat(ctx);
      return 0;
   }

   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE
    {
      CppiaExpr *body = getBody(ctx);
      BCR_CHECK;
      if (body)
         return body->runString(ctx);
      return String();
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      CppiaExpr *body = getBody(ctx);
      BCR_CHECK;
      if (body)
         return body->runObject(ctx);
      return 0;
   }

   #ifdef CPPIA_JIT

   static int SLJIT_FUNC sameObject(hx::Object *o0, hx::Object *o1)
   {
      return isCase(o0,o1,false);
   }

   // Calls the value's own toString, which may throw
   static int SLJIT_FUNC sameText(hx::Object *o0, hx::Object *o1)
   {
      TRY_NATIVE
      return isCase(o0,o1,true);
      CATCH_NATIVE
      return 0;
   }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      ExprType switchType = condition->getType();
      JitTemp test( compiler, switchType );

      condition->genCode(compiler, test, switchType);

      std::vector<JumpId> doneJumps;

      for(int i=0;i<caseCount;i++)
      {
         JumpId nextCase = 0;
         Case &c = cases[i];
         std::vector<JumpId> onMatch;
         for(int j=0;j<c.conditions.size();j++)
         {
            bool last = j==c.conditions.size()-1;
            if (switchType==etInt)
            {
               c.conditions[j]->genCode(compiler, sJitTemp1, switchType);
               if (last)
                  nextCase = compiler->compare(cmpI_NOT_EQUAL,test, sJitTemp1.as(jtInt) );
               else
                  onMatch.push_back(compiler->compare(cmpI_EQUAL,test, sJitTemp1.as(jtInt)));
            }
            else if (switchType==etFloat)
            {
               c.conditions[j]->genCode(compiler, sJitTemp1, switchType);
               if (last)
                  nextCase = compiler->fcompare(cmpD_NOT_EQUAL,test, sJitTemp1.as(jtFloat),0,false );
               else
                  onMatch.push_back(compiler->fcompare(cmpD_EQUAL,test, sJitTemp1.as(jtFloat),0,false));
            }
            else if (switchType==etString)
            {
               JitTemp cond(compiler, etString);
               c.conditions[j]->genCode(compiler, cond, etString);
               if (last)
                  nextCase = compiler->scompare(cmpP_NOT_EQUAL,test, cond);
               else
                  onMatch.push_back(compiler->scompare(cmpP_EQUAL,test, cond));
            }
            else if (switchType==etObject)
            {
               c.conditions[j]->genCode(compiler, sJitTemp1, switchType);
               bool text = c.conditions[j]->getType()==etString;
               compiler->callNative( text ? (void *)sameText : (void *)sameObject, test, sJitArg1.as(jtPointer) );
               if (text)
                  compiler->checkException();

               if (last)
                  nextCase = compiler->compare(cmpI_EQUAL, sJitReturnReg.as(jtInt), (int) 0);
               else
                  onMatch.push_back(compiler->compare(cmpI_NOT_EQUAL, sJitReturnReg.as(jtInt), (int) 0) );
            }
            else
            {
               CPPIALOG("Missing switch type\n");
               CppiaTrap();
            }
         }

         for(int m=0;m<onMatch.size();m++)
            compiler->comeFrom(onMatch[m]);

         c.body->genCode(compiler, inDest, destType);

         if (i+1<caseCount || defaultCase)
            doneJumps.push_back( compiler->jump() );

         if (nextCase)
            compiler->comeFrom(nextCase);
      }

      if (defaultCase)
         defaultCase->genCode(compiler, inDest, destType);

      for(int j=0;j<doneJumps.size();j++)
         compiler->comeFrom(doneJumps[j]);
   }
   #endif

};


struct TryExpr : public CppiaVoidExpr
{
   struct Catch
   {
      CppiaStackVar var;
      TypeData    *type;
      CppiaExpr   *body;
   };
   int       catchCount;
   CppiaExpr *body;
   std::vector<Catch> catches;


   TryExpr(CppiaStream &stream)
   {
      catchCount = stream.checkCount(stream.getInt());
      body = createCppiaExpr(stream);
      catches.resize(catchCount);
      for(int i=0;i<catchCount;i++)
      {
         catches[i].var.fromStream(stream);
         catches[i].body = createCppiaExpr(stream);
      }
   }

   const char *getName() HXCPP_OVERRIDE { return "TryExpr"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      body = body->link(inModule);
      for(int i=0;i<catchCount;i++)
      {
         Catch &c = catches[i];
         c.var.link(inModule);
         c.type = inModule.types[c.var.typeId];
         c.body = c.body->link(inModule);
      }
      return this;
   }

   void handleException(CppiaCtx* ctx, Dynamic caught) {
      //Class cls = caught.mPtr ? caught->__GetClass() : 0;
      for(int i=0;i<catchCount;i++)
      {
         Catch &c = catches[i];
         if ( c.type->isClassOf(caught) )
         {
            ctx->exception = nullptr;
            HX_STACK_BEGIN_CATCH
            c.var.set(ctx,caught);
            c.body->runVoid(ctx);
            return;
         }
      }
      HX_STACK_DO_THROW(caught);
   }

   // TODO - return types...
   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      try
      {
         body->runVoid(ctx);
      }
      catch(Dynamic caught)
      {
         handleException(ctx,caught);
         return;
      }
      if (ctx->exception)
         handleException(ctx, fromPendingException(ctx->exception));
   }

   #ifdef CPPIA_JIT
   static int SLJIT_FUNC isExceptionCatch(hx::Object *exception, TypeData *inType)
   {
      if (!inType->isClassOf(fromPendingException(exception)))
         return 0;
      HX_STACK_BEGIN_CATCH
      return 1;
   }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      ThrowList thisThrown;
      ThrowList *oldList = compiler->pushCatching(&thisThrown);
      body->genCode(compiler, inDest, destType);

      compiler->popCatching(oldList);

      if (thisThrown.size()>0)
      {
         std::vector<JumpId> handledExceptions;

         JumpId noThrow = compiler->jump();

         for(int i=0;i<thisThrown.size();i++)
            compiler->comeFrom(thisThrown[i]);

         JitVal exception = sJitCtx.star(jtPointer, offsetof(hx::StackContext, exception));
         for(int i=0;i<catches.size();i++)
         {
            Catch &c = catches[i];
            compiler->callNative((void *)isExceptionCatch, exception, c.type);
            JumpId notThisOne = compiler->compare(cmpI_EQUAL, sJitReturnReg, (int)0);

            // Exception is this type, and a thrown null binds as null
            JumpId notNull = compiler->compare(cmpP_NOT_EQUAL, exception, (void *)gThrownNull);
            compiler->move(exception, (void *)0);
            compiler->comeFrom(notNull);
            ExprType type = c.var.expressionType;
            JitVal thrown = exception;
            if (type==etString)
            {
               // This checks for an exception from toString, so the caught one goes first
               compiler->move(sJitArg0.as(jtPointer), exception);
               compiler->move(exception, (void *)0);
               thrown = sJitArg0.as(jtPointer);
            }
            compiler->convert(thrown, etObject, compiler->local(c.var.stackPos, getJitType(type), true), type);
            if (c.type->arrayType!=arrNotArray)
               genToArrayKind(compiler, JitFramePos(c.var.stackPos,jtPointer), c.type->arrayType);
            compiler->move(exception, (void *)0);

            c.body->genCode(compiler, inDest, destType);

            handledExceptions.push_back( compiler->jump() );
            compiler->comeFrom(notThisOne);
         }

         // Unhandled - go to next handler or return
         //if (compiler->hasCatching())
            compiler->addThrow();
         // Optimization
         //else compiler->addReturn();

         // handled/not thrown
         for(int i=0;i<handledExceptions.size();i++)
            compiler->comeFrom( handledExceptions[i] );
         compiler->comeFrom(noThrow);
      }
   }
   #endif
};


struct VarRef : public CppiaExpr
{
   int varId;
   CppiaStackVar *var;
   ExprType type;
   FieldStorage store;
   int      stackPos;

   VarRef(CppiaStream &stream)
   {
      varId = stream.getInt();
      var = 0;
      type = etVoid;
      stackPos = 0;
      store = fsUnknown;
   }

   ExprType getType() HXCPP_OVERRIDE { return type; }

   const char *getName() HXCPP_OVERRIDE { return "VarRef"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      // Outside a function, as a var's initial value or a class's __init__
      // body that is not a function, there is no frame to find a local in
      if (!inModule.layout)
         throw "Local variable outside a function";
      var = inModule.layout->findVar(varId);
      if (!var)
      {
         // link to cppia static...

         CPPIALOG("Could not link var %d %s.\n", varId, inModule.strings[ getStackVarNameId(varId) ].out_str() );
         inModule.layout->dump(inModule.strings,"");
         inModule.where(this);
         throw "Unknown variable";
      }

      type = var->expressionType;
      stackPos = var->stackPos;
      store = var->storeType;

      CppiaExpr *replace = 0;
      switch(store)
      {
         case fsBool:
             replace = new MemReference<bool,locStack>(this,var->stackPos);
             break;
         case fsByte:
         case fsInt:
               replace = new MemReference<int,locStack>(this,var->stackPos);
            break;
         case fsFloat:
            #ifdef HXCPP_ALIGN_FLOAT
            replace = new MemStackFloatReference(this,var->stackPos);
            #else
            replace = new MemReference<Float,locStack>(this,var->stackPos);
            #endif
            break;
         case fsString:
            replace = new MemReference<String,locStack>(this,var->stackPos);
            break;
         case fsObject:
            {
            MemReference<hx::Object *,locStack> *ref = new MemReference<hx::Object *,locStack>(this,var->stackPos);
            ref->arrayType = var->type->arrayType;
            replace = ref;
            break;
            }
         default: ;
      }
      if (replace)
      {
         replace->link(inModule);
         delete this;
         return replace;
      }

      CPPIALOG("Unknown var ref!\n");
      return this;
   }
};

CppiaStackVar *readLocal(CppiaExpr *inExpr, CppiaModule &inModule)
{
   VarRef *ref = dynamic_cast<VarRef *>(inExpr);
   return ref && inModule.layout ? inModule.layout->findVar(ref->varId) : 0;
}


/*
struct JumpBreak : public CppiaVoidExpr
{
   JumpBreak() {  }
   void runVoid(CppiaCtx *ctx)
   {
      ctx->breakJump();
   }
   const char *getName() { return "JumpBreak"; }

};

template<typename T>
struct ThrowType : public CppiaVoidExpr
{
   T* value;

   ThrowType(T *inValue=0) { value = inValue; }
   void runVoid(CppiaCtx *ctx)
   {
      throw value;
   }
   const char *getName() { return "Break/Continue"; }

};
*/

struct FlagBreak : public CppiaVoidExpr
{
   int flag;

   FlagBreak(int inFlag) : flag(inFlag) {  }
   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      ctx->breakContReturn |= flag;
   }
   const char *getName() HXCPP_OVERRIDE { return flag==bcrBreak ? "Break" : "Continue"; }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (flag==bcrBreak)
         compiler->addBreak();
      else
         compiler->addContinue();
   }
   #endif
};




struct RetVal : public CppiaVoidExpr
{
   bool      retVal;
   CppiaExpr *value;
   ExprType  returnType;

   RetVal(CppiaStream &stream,bool inRetVal)
   {
      retVal = inRetVal;
      if (retVal)
      {
         int t = stream.getInt();
         value = createCppiaExpr(stream);
         value->haxeTypeId = t;
      }
      else
         value = 0;
   }

   const char *getName() HXCPP_OVERRIDE { return "RetVal"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (value)
      {
         // There is no function to return a value from
         if (!inModule.layout)
            throw "Return outside a function";
         value = value->link(inModule);
         returnType = inModule.layout->returnType;
         if (returnType==etObject)
            value = toArrayOf(value, inModule.layout->returnArray);
      }
      else
         returnType = etNull;
      return this;
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      #ifdef DEBUG_RETURN_TYPE
      gLastRet = returnType;
      #endif
      switch(returnType)
      {
         case etInt:
            ctx->returnInt( value->runInt(ctx) );
            break;
         case etFloat:
            ctx->returnFloat( value->runFloat(ctx) );
            break;
         case etString:
            ctx->returnString( value->runString(ctx) );
            break;
         case etObject:
            ctx->returnObject( value->runObject(ctx) );
            break;
         default:
            if (value)
               value->runVoid(ctx);
      }
      #ifdef SJLJ_RETURN
      ctx->longJump();
      #else
      ctx->returnFlag();
      #endif
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (value)
      {
         if (returnType==etVoid)
            value->genCode(compiler, JitVal(), etVoid);
         else
            value->genCode(compiler, JitFramePos(0,returnType), returnType);
      }
      compiler->addReturn();
   }
   #endif
};



#ifdef CPPIA_JIT
// The operands of a binary operator as inType, each read where it is when it can
//  be. When the right takes no code to find, a constant or a local or field of
//  this, nothing runs between finding the left and the operator, so the right is
//  read in place and the left too, or found into inLeftScratch. Otherwise the
//  right is found into inRightScratch after the left, which goes into inTemp,
//  unless it is a constant or a local that finding the right does not write.
//  ioRightWrites says whether finding the right writes any local: the first
//  pass over the function finds out, and the passes after it read it. The
//  first pass measures the left in inTemp, which needs as much as in place
static void genOperands(CppiaCompiler *compiler, CppiaExpr *inLeft, CppiaExpr *inRight, ExprType inType,
                        const JitVal &inTemp, const JitVal &inLeftScratch, const JitVal &inRightScratch,
                        bool &ioRightWrites, JitVal &outLeft, JitVal &outRight)
{
   outRight = inRight->genOperand(compiler, inType, false);
   if (outRight.valid())
   {
      outLeft = inLeft->genOperand(compiler, inType, false);
      if (!outLeft.valid())
      {
         inLeft->genCode(compiler, inLeftScratch, inType);
         outLeft = inLeftScratch;
      }
      return;
   }

   outLeft = ioRightWrites ? JitVal() : inLeft->genOperand(compiler, inType, true);
   if (!outLeft.valid())
   {
      inLeft->genCode(compiler, inTemp, inType);
      outLeft = inTemp;
   }
   int writes = compiler->localWrites();
   inRight->genCode(compiler, inRightScratch, inType);
   if (compiler->countingLocals())
      ioRightWrites = compiler->localWrites()!=writes;
   outRight = inRightScratch;
}
#endif

struct BinOp : public CppiaExpr
{
   CppiaExpr *left;
   CppiaExpr *right;
   ExprType type;
   #ifdef CPPIA_JIT
   // Whether finding the right operand writes a local, for genOperands
   bool rightWrites;
   #endif

   BinOp(CppiaStream &stream)
   {
      left = createCppiaExpr(stream);
      right = createCppiaExpr(stream);
      type = etFloat;
      #ifdef CPPIA_JIT
      rightWrites = true;
      #endif
   }

   ExprType getType() HXCPP_OVERRIDE { return type; }

   const char *getName() HXCPP_OVERRIDE =0;
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      left = left->link(inModule);
      right = right->link(inModule);

      if (left->getType()==etInt && right->getType()==etInt)
         type = etInt;
      else
         type = etFloat;
      return this;
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (type==etInt)
         return Dynamic(runInt(ctx)).mPtr;
      return Dynamic(runFloat(ctx)).mPtr;
   }
   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (type==etInt)
         return String(runInt(ctx));
      return String(runFloat(ctx));
   }
};


struct OpMult : public BinOp
{
   OpMult(CppiaStream &stream) : BinOp(stream) { }

   const char *getName() HXCPP_OVERRIDE { return "OpMult"; }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int lval = left->runInt(ctx);
      BCR_CHECK;
      return lval * right->runInt(ctx);
   }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (type==etInt)
         return runInt(ctx);
      Float lval = left->runFloat(ctx);
      BCR_CHECK;
      return lval * right->runFloat(ctx);
   }
   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (destType==etVoid)
      {
         left->genCode(compiler,JitVal(),etVoid);
         right->genCode(compiler,JitVal(),etVoid);
      }
      else if (destType==etInt || (left->getType()==etInt && right->getType()==etInt) )
      {
         JitTemp lval(compiler,jtInt);
         JitVal l, r;
         genOperands(compiler, left, right, etInt, lval, sJitTemp0.as(jtInt), sJitTemp0.as(jtInt), rightWrites, l, r);
         if (destType==etInt)
            compiler->mult(inDest.as(jtInt),l,r,false);
         else
         {
            compiler->mult(sJitTemp1.as(jtInt),l,r,false);
            compiler->convert(sJitTemp1.as(jtInt),etInt, inDest, destType);
         }
      }
      else
      {
         JitTemp lval(compiler,jtFloat);
         JitVal l, r;
         genOperands(compiler, left, right, etFloat, lval, sJitTempF0, sJitTempF0, rightWrites, l, r);
         if (destType==etFloat && !isMemoryVal(inDest) )
         {
            compiler->mult(inDest.as(jtFloat),l,r,true);
         }
         else
         {
            compiler->mult(sJitTempF1,l,r,true);
            compiler->convert(sJitTempF1,etFloat, inDest, destType);
         }
      }
   }
   #endif
};


struct OpSub : public BinOp
{
   OpSub(CppiaStream &stream) : BinOp(stream) { }
   const char *getName() HXCPP_OVERRIDE { return "OpSub"; }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int lval = left->runInt(ctx);
      BCR_CHECK;
      return lval - right->runInt(ctx);
   }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (type==etInt)
         return runInt(ctx);
      Float lval = left->runFloat(ctx);
      BCR_CHECK;
      return lval - right->runFloat(ctx);
   }
   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (destType==etVoid)
      {
         left->genCode(compiler,JitVal(),etVoid);
         right->genCode(compiler,JitVal(),etVoid);
      }
      else if (destType==etInt || (left->getType()==etInt && right->getType()==etInt) )
      {
         JitTemp lval(compiler,jtInt);
         JitVal l, r;
         genOperands(compiler, left, right, etInt, lval, sJitTemp0.as(jtInt), sJitTemp0.as(jtInt), rightWrites, l, r);
         if (destType==etInt)
         {
            compiler->sub(inDest.as(jtInt),l,r,false);
         }
         else
         {
            compiler->sub(sJitTemp1.as(jtInt),l,r,false);
            compiler->convert(sJitTemp1.as(jtInt),etInt, inDest, destType);
         }
      }
      else
      {
         JitTemp lval(compiler,jtFloat);
         JitVal l, r;
         genOperands(compiler, left, right, etFloat, lval, sJitTempF0, sJitTempF0, rightWrites, l, r);
         if (destType==etFloat)
            compiler->sub(inDest.as(jtFloat),l,r,true);
         else
         {
            compiler->sub(sJitTempF1,l,r,true);
            compiler->convert(sJitTempF1,etFloat, inDest, destType);
         }
      }
   }
   #endif

};

struct OpDiv : public BinOp
{
   OpDiv(CppiaStream &stream) : BinOp(stream) { }

   const char *getName() HXCPP_OVERRIDE { return "OpDiv"; }
   ExprType getType() HXCPP_OVERRIDE { return etFloat; }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      // Int division - if you use 'cast' - do as float then cast to int
      Float lval = left->runFloat(ctx);
      BCR_CHECK;
      return lval / right->runFloat(ctx);
   }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      Float lval = left->runFloat(ctx);
      BCR_CHECK;
      return lval / right->runFloat(ctx);
   }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      BinOp::link(inModule);
      type = etFloat;
      return this;
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (destType==etVoid)
      {
         left->genCode(compiler,JitVal(),etVoid);
         right->genCode(compiler,JitVal(),etVoid);
      }
      else
      {
         JitTemp lval(compiler,jtFloat);
         JitVal l, r;
         genOperands(compiler, left, right, etFloat, lval, sJitTempF0, sJitTempF0, rightWrites, l, r);
         if (destType==etFloat)
         {
            compiler->fdiv(inDest,l,r);
         }
         else
         {
            compiler->fdiv(sJitTempF0,l,r);
            compiler->convert(sJitTempF0, etFloat, inDest, destType);
         }
      }
   }
   #endif

};



struct ThrowExpr : public CppiaVoidExpr
{
   CppiaExpr *value;
   ThrowExpr(CppiaStream &stream)
   {
      value = createCppiaExpr(stream);
   }
   const char *getName() HXCPP_OVERRIDE { return "ThrowExpr"; }
   // It gives no value, but it can stand where one is wanted, as a call's argument
   //  or what a switch looks at. The code around it needs a type to make a place
   //  for that value, which is never reached
   ExprType getType() HXCPP_OVERRIDE { return etObject; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      value = value->link(inModule);
      return this;
   }
   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      HX_STACK_DO_THROW( Dynamic(value->runObject(ctx)) );
   }
   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JitVal exception = sJitCtx.star(jtPointer, offsetof(hx::StackContext, exception));
      value->genCode(compiler, exception, etObject);
      // 0 there would mean nothing was thrown
      JumpId notNull = compiler->notNull(exception);
      compiler->move(exception, (void *)gThrownNull);
      compiler->comeFrom(notNull);
      #ifdef HXCPP_STACK_TRACE
      compiler->callNative( (void *)jitSetLastException );
      #endif
      compiler->addThrow();
   }
   #endif
};

struct OpNot : public CppiaBoolExpr
{
   CppiaExpr *value;
   OpNot(CppiaStream &stream)
   {
      value = createCppiaExpr(stream);
   }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      value = value->link(inModule);
      return this;
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      return ! value->runInt(ctx);
   }

   #ifdef CPPIA_JIT
   JumpId genCompare(CppiaCompiler *compiler,bool inReverse,LabelId inLabel) HXCPP_OVERRIDE
   {
      return value->genCompare(compiler, !inReverse, inLabel);
   }
   #endif

};

struct OpAnd : public CppiaBoolExpr
{
   CppiaExpr *left;
   CppiaExpr *right;
   OpAnd(CppiaStream &stream)
   {
      left = createCppiaExpr(stream);
      right = createCppiaExpr(stream);
   }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      left = left->link(inModule);
      right = right->link(inModule);
      return this;
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int l =  left->runInt(ctx);
      BCR_CHECK;
      return l && right->runInt(ctx);
   }


   #ifdef CPPIA_JIT
   JumpId genCompare(CppiaCompiler *compiler,bool inReverse,LabelId inLabel) HXCPP_OVERRIDE
   {
      if (inReverse)
      {
         // !left || !right
         if (inLabel)
         {
            left->genCompare(compiler, true, inLabel);
            right->genCompare(compiler, true, inLabel);
         }
         else
         {
            // !left || !right
            JumpId someBad = left->genCompare(compiler, true, 0);
            // Left is false, goto someBad for a jump

            // If right is also not good, skip the unconditional jump
            JumpId noneBad = right->genCompare(compiler, false, 0);

            compiler->comeFrom(someBad);
            JumpId result = compiler->jump(inLabel);

            compiler->comeFrom(noneBad);
            return result;
         }
      }
      else
      {
         JumpId leftFalse = left->genCompare(compiler, true, 0);

         JumpId result = right->genCompare(compiler, false, inLabel);

         compiler->comeFrom(leftFalse);

         return result;
      }
      return 0;
   }
   #endif

};


struct OpOr : public OpAnd
{
   OpOr(CppiaStream &stream) : OpAnd(stream) { }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int l =  left->runInt(ctx);
      BCR_CHECK;
      return l || right->runInt(ctx);
   }


   #ifdef CPPIA_JIT
   JumpId genCompare(CppiaCompiler *compiler,bool inReverse,LabelId inLabel) HXCPP_OVERRIDE
   {
      if (inReverse)
      {
         // !left && !right
         //  don't jump if left true..
         JumpId leftTrue = left->genCompare(compiler, false, 0);

         JumpId result = right->genCompare(compiler, true, inLabel);

         compiler->comeFrom(leftTrue);

         return result;

      }
      else if (inLabel)
      {
         left->genCompare(compiler, false, inLabel);
         right->genCompare(compiler, false, inLabel);
      }
      else
      {
         // left || right
         JumpId someGood = left->genCompare(compiler, false, 0);
         // Left is true, goto someGood for a jump

         // If right is also not good, skip the unconditional jump
         JumpId noneGood = right->genCompare(compiler, true, 0);

         compiler->comeFrom(someGood);
         JumpId result = compiler->jump(inLabel);

         compiler->comeFrom(noneGood);
         return result;
      }
      return 0;

   }
   #endif



};




struct BitNot : public CppiaIntExpr
{
   CppiaExpr *left;
   BitNot(CppiaStream &stream)
   {
      left = createCppiaExpr(stream);
   }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      left = left->link(inModule);
      return this;
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      return ~left->runInt(ctx);
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      left->genCode(compiler, sJitTemp0, etInt);
      if (destType==etInt)
         compiler->bitNot(inDest.as(jtInt), sJitTemp0 );
      else
      {
         compiler->bitNot( sJitTemp0.as(jtInt), sJitTemp0.as(jtInt) );
         compiler->convert(sJitTemp0, etInt, inDest, destType);
      }
   }
   #endif
};

struct BitOpBase : public CppiaIntExpr
{
   CppiaExpr *left;
   CppiaExpr *right;
   #ifdef CPPIA_JIT
   // Whether finding the right operand writes a local, for genOperands
   bool rightWrites;
   #endif
   BitOpBase(CppiaStream &stream)
   {
      left = createCppiaExpr(stream);
      right = createCppiaExpr(stream);
      #ifdef CPPIA_JIT
      rightWrites = true;
      #endif
   }
   const char *getName() HXCPP_OVERRIDE = 0;
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      left = left->link(inModule);
      right = right->link(inModule);
      return this;
   }


   #ifdef CPPIA_JIT
   virtual BitOp getBitOp() = 0;

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JitTemp tLeft(compiler, jtInt);
      JitVal l, r;
      genOperands(compiler, left, right, etInt, tLeft, sJitTemp0.as(jtInt), sJitTemp2, rightWrites, l, r);
      if (destType==etInt)
         compiler->bitOp( getBitOp(), inDest, l, r );
      else
      {
         compiler->bitOp( getBitOp(), sJitTemp2.as(jtInt), l, r );
         compiler->convert(sJitTemp2, etInt, inDest, destType);
      }
   }
   #endif
};

struct BitAnd : public BitOpBase
{
   BitAnd(CppiaStream &stream) : BitOpBase(stream) { }
   const char *getName() HXCPP_OVERRIDE { return "BitAnd"; }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int l = left->runInt(ctx);
      BCR_CHECK;
      return l & right->runInt(ctx);
   }

   #ifdef CPPIA_JIT
   BitOp getBitOp() HXCPP_OVERRIDE { return bitOpAnd; }
   #endif
};

struct BitOr : public BitOpBase
{
   BitOr(CppiaStream &stream) : BitOpBase(stream) { }
   const char *getName() HXCPP_OVERRIDE { return "BitOr"; }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int l = left->runInt(ctx);
      BCR_CHECK;
      return l | right->runInt(ctx);
   }
   #ifdef CPPIA_JIT
   BitOp getBitOp() HXCPP_OVERRIDE { return bitOpOr; }
   #endif
};


struct BitXOr : public BitOpBase
{
   BitXOr(CppiaStream &stream) : BitOpBase(stream) { }
   const char *getName() HXCPP_OVERRIDE { return "BitXOr"; }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int l = left->runInt(ctx);
      BCR_CHECK;
      return l ^ right->runInt(ctx);
   }
   #ifdef CPPIA_JIT
   BitOp getBitOp() HXCPP_OVERRIDE { return bitOpXOr; }
   #endif
};


struct BitUSR : public BitOpBase
{
   BitUSR(CppiaStream &stream) : BitOpBase(stream) { }
   const char *getName() HXCPP_OVERRIDE { return "BitUSR"; }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int l = left->runInt(ctx);
      BCR_CHECK;
      return  hx::UShr(l , right->runInt(ctx));
   }
   #ifdef CPPIA_JIT
   BitOp getBitOp() HXCPP_OVERRIDE { return bitOpUSR; }
   #endif
};


struct BitShiftR : public BitOpBase
{
   BitShiftR(CppiaStream &stream) : BitOpBase(stream) { }
   const char *getName() HXCPP_OVERRIDE { return "BitShiftR"; }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int l = left->runInt(ctx);
      BCR_CHECK;
      return  l >> right->runInt(ctx);
   }
   #ifdef CPPIA_JIT
   BitOp getBitOp() HXCPP_OVERRIDE { return bitOpShiftR; }
   #endif
};


struct BitShiftL : public BitOpBase
{
   BitShiftL(CppiaStream &stream) : BitOpBase(stream) { }
   const char *getName() HXCPP_OVERRIDE { return "BitShiftL"; }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int l = left->runInt(ctx);
      BCR_CHECK;
      return  l << right->runInt(ctx);
   }
   #ifdef CPPIA_JIT
   BitOp getBitOp() HXCPP_OVERRIDE { return bitOpShiftL; }
   #endif
};




#ifdef CPPIA_JIT

template<bool KNOWN_NUMBER>
void SLJIT_FUNC dynamicAddStr(hx::Object *inObj1, hx::Object *inObj2, String *outString) {
   TRY_NATIVE
   JitStore(outString, addDynamics(Dynamic(inObj1), Dynamic(inObj2), KNOWN_NUMBER));
   CATCH_NATIVE
}
template<bool KNOWN_NUMBER>
void *SLJIT_FUNC dynamicAddObj(hx::Object *inObj1, hx::Object *inObj2) {
   TRY_NATIVE
   return addDynamics(Dynamic(inObj1), Dynamic(inObj2), KNOWN_NUMBER).mPtr;
   CATCH_NATIVE
   return 0;
}
template<bool KNOWN_NUMBER>
int SLJIT_FUNC dynamicAddInt(hx::Object *inObj1, hx::Object *inObj2) {
   TRY_NATIVE
   return addDynamics(Dynamic(inObj1), Dynamic(inObj2), KNOWN_NUMBER);
   CATCH_NATIVE
   return 0;
}
template<bool KNOWN_NUMBER>
void SLJIT_FUNC dynamicAddFloat(hx::Object *inObj1, hx::Object *inObj2, double *outResult) {
   TRY_NATIVE
   JitStore(outResult, addDynamics(Dynamic(inObj1), Dynamic(inObj2), KNOWN_NUMBER));
   CATCH_NATIVE
}

void SLJIT_FUNC strAddStrToStrOver(String *ioStr, String *inStr1) {
   JitStore(ioStr, JitLoad(ioStr) + JitLoad(inStr1));
}
void SLJIT_FUNC strAddStrToStr(String *inStr0, String *inStr1, String *outStr) {
   JitStore(outStr, JitLoad(inStr0) + JitLoad(inStr1));
}
hx::Object *SLJIT_FUNC strAddStrToObj(String *inStr0, String *inStr1) {
   TRY_NATIVE
   hx::Object *result = Dynamic(JitLoad(inStr0) + JitLoad(inStr1)).mPtr;
   return result;
   CATCH_NATIVE
   return 0;
}

#endif


template<bool AS_DYNAMIC>
struct SpecialAdd : public CppiaExpr
{
   CppiaExpr *left;
   CppiaExpr *right;
   bool      knownNumber;

   SpecialAdd(const CppiaExpr *inSrc, CppiaExpr *inLeft, CppiaExpr *inRight)
      : CppiaExpr(inSrc)
   {
      left = inLeft;
      right = inRight;
      knownNumber = isKnownNumber(left) || isKnownNumber(right);
   }
   const char *getName() HXCPP_OVERRIDE { return "SpecialAdd"; }
   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      left->runVoid(ctx);
      right->runVoid(ctx);
   }
   String runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (AS_DYNAMIC)
      {
         Dynamic lval = left->runObject(ctx);
         BCR_CHECK;
         return addDynamics(lval, right->runObject(ctx), knownNumber);
      }
      else
      {
         String lval = left->runString(ctx);
         BCR_CHECK;
         return lval + right->runString(ctx);
      }
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (AS_DYNAMIC)
      {
         Dynamic lval = left->runObject(ctx);
         BCR_CHECK;
         return addDynamics(lval, right->runObject(ctx), knownNumber).mPtr;
      }

      return Dynamic(runString(ctx)).mPtr;
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (AS_DYNAMIC)
      {
         Dynamic lval = left->runObject(ctx);
         BCR_CHECK;
         return addDynamics(lval, right->runObject(ctx), knownNumber)->__ToInt();
      }

      left->runVoid(ctx);
      BCR_CHECK;
      right->runVoid(ctx);
      return 0;
   }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (AS_DYNAMIC)
      {
         Dynamic lval = left->runObject(ctx);
         BCR_CHECK;
         return addDynamics(lval, right->runObject(ctx), knownNumber)->__ToDouble();
      }

      left->runVoid(ctx);
      BCR_CHECK;
      right->runVoid(ctx);
      return 0;
   }
   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (!AS_DYNAMIC)
      {
         // String version
         if (destType==etObject || destType==etString)
         {
            JitTemp s0(compiler,jtString);
            JitTemp s1(compiler,jtString);
            left->genCode(compiler, s0, etString);
            right->genCode(compiler, s1, etString);
            compiler->add( sJitTemp0, s0.getReg().as(jtPointer), s0.offset );
            compiler->add( sJitTemp1, s1.getReg().as(jtPointer), s1.offset );
            if (destType==etString)
            {
               compiler->callNative((void *)strAddStrToStrOver, sJitTemp0.as(jtPointer), sJitTemp1.as(jtPointer));
               compiler->move(inDest.as(jtInt), s0.as(jtInt));
               compiler->move(inDest.as(jtPointer)+StringOffset::Ptr, s0.as(jtPointer)+StringOffset::Ptr);
            }
            else // Object
            {
               compiler->callNative((void *)strAddStrToObj, sJitTemp0.as(jtPointer), sJitTemp1.as(jtPointer));
               compiler->checkException();
               compiler->move( inDest, sJitReturnReg.as(jtPointer) );
            }
         }
         else
         {
            left->genCode(compiler, JitVal(), etObject);
            right->genCode(compiler, JitVal(), etObject);
         }
      }
      else if (destType==etInt || destType==etFloat || destType==etObject)
      {
         // Two Ints, from Int boxes or not, add as Ints, and wrap, and Ints and
         //  Floats from boxes add as Floats, as Dynamic's + adds them. Anything
         //  else takes it, with the Ints boxed as before, as does a Float that is
         //  not in a box yet, which boxes as an Int when it is whole and small
         ExprType leftType = dynamicOperandType(left, false);
         ExprType rightType = dynamicOperandType(right, false);
         JitTemp lhs(compiler, leftType);
         left->genCode(compiler, lhs, leftType);
         JitTemp rhs(compiler, rightType);
         right->genCode(compiler, rhs, rightType);

         std::vector<JumpId> done;
         std::vector<JumpId> notInt;
         std::vector<JumpId> general;
         genIntOperand(compiler, lhs, leftType, sJitTemp2, general, notInt);
         genIntOperand(compiler, rhs, rightType, sJitTemp1, general, notInt);
         compiler->add(sJitTemp1.as(jtInt), sJitTemp2.as(jtInt), sJitTemp1.as(jtInt));
         compiler->convert(sJitTemp1.as(jtInt), etInt, inDest, destType);
         done.push_back( compiler->jump() );

         jumpsHere(compiler, notInt);
         genFloatOperand(compiler, lhs, leftType, sJitTempF1, general);
         genFloatOperand(compiler, rhs, rightType, sJitTempF2, general);
         compiler->add(sJitTempF1, sJitTempF1, sJitTempF2);
         compiler->convert(sJitTempF1, etFloat, inDest, destType);
         done.push_back( compiler->jump() );

         jumpsHere(compiler, general);
         JitTemp leftObj(compiler, jtPointer);
         JitTemp rightObj(compiler, jtPointer);
         JitVal o0 = genBoxedOperand(compiler, lhs, leftType, leftObj);
         JitVal o1 = genBoxedOperand(compiler, rhs, rightType, rightObj);
         genDynamicAdd(compiler, o0, o1, inDest, destType);
         jumpsHere(compiler, done);
      }
      else
      {
         JitTemp tLeft(compiler,jtPointer);
         left->genCode(compiler, tLeft, etObject);
         right->genCode(compiler, sJitTemp1.as(jtPointer), etObject);
         genDynamicAdd(compiler, tLeft, sJitTemp1.as(jtPointer), inDest, destType);
      }
   }

   // Dynamic's + on the objects at inLeft and inRight, its result as destType
   void genDynamicAdd(CppiaCompiler *compiler, const JitVal &inLeft, const JitVal &inRight,
                             const JitVal &inDest, ExprType destType)
   {
      void *func = 0;
      switch(destType)
      {
         case etString:
            func = knownNumber ? (void *)dynamicAddStr<true> : (void *)dynamicAddStr<false>;
            if (inDest.offset==0)
            {
               compiler->callNative(func, inLeft, inRight, inDest.getReg());
               compiler->checkException();
            }
            else
            {
               compiler->add(sJitTemp2, inDest.getReg(), inDest.offset);
               compiler->callNative(func, inLeft, inRight, sJitTemp2);
               compiler->checkException();
            }
            break;

         case etObject:
            func = knownNumber ? (void *)dynamicAddObj<true> : (void *)dynamicAddObj<false>;
            compiler->callNative(func, inLeft, inRight);
            compiler->checkException();
            compiler->move(inDest, sJitReturnReg.as(jtPointer));
            break;

         case etInt:
            func = knownNumber ? (void *)dynamicAddInt<true> : (void *)dynamicAddInt<false>;
            compiler->callNative(func, inLeft, inRight);
            compiler->checkException();
            compiler->move(inDest, sJitReturnReg.as(jtInt));
            break;

         case etFloat:
            func = knownNumber ? (void *)dynamicAddFloat<true> : (void *)dynamicAddFloat<false>;
            if (isMemoryVal(inDest))
            {
               compiler->callNative(func, inLeft, inRight,inDest.as(jtFloat));
               compiler->checkException();
            }
            else
            {
               JitTemp result(compiler,jtFloat);
               compiler->callNative(func, inLeft, inRight, result);
               compiler->checkException();
               compiler->move(inDest,result);
            }
            break;


         default:
            // Nothing to do
            ;
      }
   }
   #endif
};

struct OpNeg : public CppiaExpr
{
   CppiaExpr *value;
   ExprType type;
   OpNeg(CppiaStream &stream)
   {
      value = createCppiaExpr(stream);
   }
   const char *getName() HXCPP_OVERRIDE { return "OpNeg"; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      value = value->link(inModule);
      type = value->getType()==etInt ? etInt : etFloat;
      return this;
   }

   ExprType getType() HXCPP_OVERRIDE { return type; }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE { value->runVoid(ctx); }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      return - value->runInt(ctx);
   }
   // An Int negated stays an Int: -0 is 0 and -(-2147483648) wraps, as in
   // compiled code
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (type==etInt)
         return runInt(ctx);
      return - value->runFloat(ctx);
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (type==etInt)
         return Dynamic(runInt(ctx)).mPtr;
      return Dynamic(- value->runFloat(ctx)).mPtr;
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (destType==etInt)
      {
         value->genCode(compiler, sJitTemp0.as(jtInt), etInt);
         compiler->negate(inDest, sJitTemp0.as(jtInt) );
      }
      else if (type==etInt)
      {
         value->genCode(compiler, sJitTemp0.as(jtInt), etInt);
         compiler->negate(sJitTemp0.as(jtInt), sJitTemp0.as(jtInt) );
         compiler->convert(sJitTemp0, etInt, inDest, destType);
      }
      else
      {
         value->genCode(compiler, sJitTempF0, etFloat);
         if (destType==etFloat)
         {
            compiler->negate(inDest.as(jtFloat), sJitTempF0 );
         }
         else
         {
            compiler->negate(sJitTempF0, sJitTempF0);
            compiler->convert(sJitTempF0, etFloat, inDest, destType);
         }
      }
   }
   #endif
};

struct OpAdd : public BinOp
{
   OpAdd(CppiaStream &stream) : BinOp(stream)
   {
   }

   const char *getName() HXCPP_OVERRIDE { return "Add"; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      BinOp::link(inModule);

      if (left->getType()==etString || right->getType()==etString )
      {
         CppiaExpr *result = new SpecialAdd<false>(this,left,right);
         delete this;
         return result;
      }
      else if ( !isNumeric(left->getType()) || left->isBoolInt() ||
                !isNumeric(right->getType()) || right->isBoolInt() )
      {
         CppiaExpr *result = new SpecialAdd<true>(this,left,right);
         delete this;
         return result;
      }

      return this;
   }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      left->runVoid(ctx);
      BCR_VCHECK;
      right->runVoid(ctx);
   }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      int lval = left->runInt(ctx);
      BCR_CHECK;
      return lval + right->runInt(ctx);
   }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (type==etInt)
         return runInt(ctx);
      Float lval = left->runFloat(ctx);
      BCR_CHECK;
      return lval + right->runFloat(ctx);
   }
   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (destType==etVoid)
      {
         left->genCode(compiler,JitVal(),etVoid);
         right->genCode(compiler,JitVal(),etVoid);
      }
      else if (destType==etInt || (left->getType()==etInt && right->getType()==etInt) )
      {
         JitTemp temp(compiler,jtInt);
         JitVal l, r;
         genOperands(compiler, left, right, etInt, temp, sJitTemp0.as(jtInt), sJitTemp0.as(jtInt), rightWrites, l, r);
         if (destType==etInt)
         {
            compiler->add( inDest, l, r );
         }
         else
         {
            compiler->add( sJitTemp0.as(jtInt), l, r );
            compiler->convert(sJitTemp0, etInt, inDest, destType);
         }
      }
      else
      {
         JitTemp temp(compiler,jtFloat);
         JitVal l, r;
         genOperands(compiler, left, right, etFloat, temp, sJitTempF0, sJitTempF0, rightWrites, l, r);
         if (destType==etObject || destType==etString)
         {
            compiler->add( sJitTempF0, l, r );
            compiler->convert(sJitTempF0, etFloat, inDest, destType);
         }
         else
         {
            compiler->add( inDest, l, r );
         }
      }
   }
   #endif
};

#ifdef CPPIA_JIT
static void SLJIT_FUNC double_mod(double *params)
{
   JitStore(params, hx::DoubleMod(JitArg(params,0), JitArg(params,1)));
}
#endif

struct OpMod : public BinOp
{
   OpMod(CppiaStream &stream) : BinOp(stream)
   {
   }
   const char *getName() HXCPP_OVERRIDE { return "OpMod"; }

   // Need this for /0 behaviour
   ExprType getType() HXCPP_OVERRIDE { return etFloat; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      BinOp::link(inModule);
      type = etFloat;
      return this;
   }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (left->getType()==etInt && right->getType()==etInt)
      {
         int lval = left->runInt(ctx);
         BCR_CHECK;
         int rval = right->runInt(ctx);
         // 0 gives NaN and INT_MIN % -1 traps - the double path keeps
         // the old behaviour for both
         if (rval!=0 && rval!=-1)
            return lval % rval;
         return hx::DoubleMod(lval,rval);
      }
      double lval = left->runFloat(ctx);
      BCR_CHECK;
      return hx::DoubleMod(lval,right->runFloat(ctx));
   }
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (left->getType()==etInt && right->getType()==etInt)
      {
         int lval = left->runInt(ctx);
         BCR_CHECK;
         int rval = right->runInt(ctx);
         if (rval!=0 && rval!=-1)
            return (Float)(lval % rval);
         return hx::DoubleMod(lval,rval);
      }
      Float lval = left->runFloat(ctx);
      BCR_CHECK;
      return hx::DoubleMod(lval,right->runFloat(ctx));
   }

   #ifdef CPPIA_JIT
   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      if (destType==etVoid)
      {
         left->genCode(compiler,JitVal(),etVoid);
         right->genCode(compiler,JitVal(),etVoid);
      }
      else if (left->getType()==etInt && right->getType()==etInt)
      {
         // A constant divisor other than 0 and -1, as in i % 1000, needs neither the
         //  check below nor the temporaries: the dividend goes straight into the
         //  register the division takes it in, and the divisor in as an immediate
         int divisor = 0;
         if (right->getConstantInt(divisor) && divisor!=0 && divisor!=-1)
         {
            left->genCode(compiler, sJitTemp0, etInt);
            compiler->move(sJitTemp1.as(jtInt), divisor);
            compiler->divmod();
            compiler->convert(sJitTemp1, etInt, inDest, destType);
            return;
         }

         // Integer modulo with a real division instead of two int->double
         // conversions plus a native fmod call.  Divisors 0 and -1 bail to
         // the double path (division traps: by zero, and INT_MIN % -1).
         JitTemp leftVal(compiler,etInt);
         left->genCode(compiler, leftVal, etInt);
         JitTemp rightVal(compiler,etInt);
         right->genCode(compiler, rightVal, etInt);

         compiler->move(sJitTemp0.as(jtInt), leftVal);
         compiler->move(sJitTemp1.as(jtInt), rightVal);

         // unsigned (divisor+1) <= 1 catches exactly 0 and -1
         compiler->add(sJitTemp2.as(jtInt), sJitTemp1.as(jtInt), (int)1);
         JumpId bail = compiler->compare(cmpI_LESS_EQUAL, sJitTemp2.as(jtInt), (int)1, 0);

         // quotient -> R0, remainder -> R1
         compiler->divmod();
         compiler->convert(sJitTemp1.as(jtInt), etInt, inDest, destType);
         JumpId done = compiler->jump();

         compiler->comeFrom(bail);
         JitTemp leftRightVal(compiler,etFloat, sizeof(Float)*2 );
         compiler->convert(leftVal, etInt, leftRightVal, etFloat);
         compiler->convert(rightVal, etInt, leftRightVal + sizeof(Float), etFloat);
         compiler->add(sJitArg0, leftRightVal.getReg(), leftRightVal.offset );
         compiler->callNative((void *)double_mod, sJitArg0 );
         compiler->convert(leftRightVal,etFloat,inDest,destType);

         compiler->comeFrom(done);
      }
      else if (isIntOrObject(left->getType()) && isIntOrObject(right->getType()))
      {
         // A Dynamic holding an Int box and an Int, or two such Dynamics: the Int
         //  remainder above, which is what fmod gives for them, with the sign of
         //  the dividend on a 0. Other Dynamics, and divisors 0 and -1, take fmod
         ExprType leftType = left->getType();
         ExprType rightType = right->getType();
         JitTemp leftVal(compiler, leftType);
         left->genCode(compiler, leftVal, leftType);
         JitTemp rightVal(compiler, rightType);
         right->genCode(compiler, rightVal, rightType);

         std::vector<JumpId> general;
         genIntOperand(compiler, leftVal, leftType, sJitTemp2, general, general);
         genIntOperand(compiler, rightVal, rightType, sJitTemp1, general, general);
         compiler->add(sJitTemp0.as(jtInt), sJitTemp1.as(jtInt), (int)1);
         general.push_back( compiler->compare(cmpI_LESS_EQUAL, sJitTemp0.as(jtInt), (int)1, 0) );
         compiler->move(sJitTemp0.as(jtInt), sJitTemp2.as(jtInt));
         compiler->divmod();
         if (destType==etInt)
            compiler->move(inDest.as(jtInt), sJitTemp1.as(jtInt));
         else
         {
            compiler->convert(sJitTemp1.as(jtInt), etInt, sJitTempF0, etFloat);
            JumpId notZero = compiler->compare(cmpI_NOT_ZERO, sJitTemp1.as(jtInt), (int)0, 0);
            JumpId notNegative = compiler->compare(cmpI_SIG_GREATER_EQUAL, sJitTemp2.as(jtInt), (int)0, 0);
            compiler->negate(sJitTempF0, sJitTempF0);
            compiler->comeFrom(notZero);
            compiler->comeFrom(notNegative);
            compiler->convert(sJitTempF0, etFloat, inDest, destType);
         }
         JumpId done = compiler->jump();

         jumpsHere(compiler, general);
         JitTemp leftRightVal(compiler,etFloat, sizeof(Float)*2 );
         compiler->convert(leftVal, leftType, leftRightVal, etFloat);
         compiler->convert(rightVal, rightType, leftRightVal + sizeof(Float), etFloat);
         compiler->add(sJitArg0, leftRightVal.getReg(), leftRightVal.offset );
         compiler->callNative((void *)double_mod, sJitArg0 );
         compiler->convert(leftRightVal,etFloat,inDest,destType);

         compiler->comeFrom(done);
      }
      else
      {
         JitTemp leftRightVal(compiler,etFloat, sizeof(Float)*2 );
         left->genCode(compiler, leftRightVal, etFloat);
         right->genCode(compiler, leftRightVal + sizeof(Float), etFloat);
         compiler->add(sJitArg0, leftRightVal.getReg(), leftRightVal.offset );
         compiler->callNative((void *)double_mod, sJitArg0 );
         compiler->convert(leftRightVal,etFloat,inDest,destType);
      }
   }
   #endif
};

struct CrementExpr : public CppiaExpr
{
   CrementOp op;
   CppiaExpr *lvalue;

   CrementExpr(CppiaStream &stream,CrementOp inOp)
   {
      op = inOp;
      lvalue = createCppiaExpr(stream);
   }
   const char *getName() HXCPP_OVERRIDE { return "CrementExpr"; }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      if (CppiaStackVar *local = readLocal(lvalue, inModule))
         local->writes++;
      lvalue = lvalue->link(inModule);
      CppiaExpr *replace = lvalue->makeCrement( op );
      if (!replace)
      {
         CPPIALOG("Could not create increment operator\n");
         inModule.where(lvalue);
         throw "Bad increment";
      }
      replace->link(inModule);
      delete this;
      return replace;
   }
};

struct OpCompareBase : public CppiaBoolExpr
{
   enum CompareType { compFloat, compInt, compString, compDynamic };

   CppiaExpr *left;
   CppiaExpr *right;
   CompareType compareType;
   #ifdef CPPIA_JIT
   // Whether finding the right operand writes a local, for genOperands
   bool rightWrites;
   #endif

   OpCompareBase(CppiaStream &stream)
   {
      left = createCppiaExpr(stream);
      right = createCppiaExpr(stream);
      compareType = compDynamic;
      #ifdef CPPIA_JIT
      rightWrites = true;
      #endif
   }

   const char *getName() HXCPP_OVERRIDE { return "OpCompare"; }

   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      left = left->link(inModule);
      right = right->link(inModule);
      ExprType t1 = left->getType();
      ExprType t2 = right->getType();

      if (isNumeric(t1) && isNumeric(t2))
      {
         compareType = t1==etInt && t2==etInt ? compInt : compFloat;
      }
      else if (t1==etString || t2==etString)
      {
         compareType = compString;
      }
      else
         compareType = compDynamic;

      return this;
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      bool result = runInt(ctx);
      return Dynamic(result).mPtr;
   }
};

template<typename COMPARE>
struct OpCompare : public OpCompareBase
{
   COMPARE compare;

   OpCompare(CppiaStream &stream)
      : OpCompareBase(stream) { }

   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      switch(compareType)
      {
         case compFloat:
         {
            Float leftVal = left->runFloat(ctx);
            BCR_CHECK;
            Float rightVal = right->runFloat(ctx);
            return compare.test(leftVal,rightVal);
         }
         case compInt:
         {
            int leftVal = left->runInt(ctx);
            BCR_CHECK;
            int rightVal = right->runInt(ctx);
            return compare.test(leftVal,rightVal);
         }
         case compString:
         {
            String leftVal = left->runString(ctx);
            BCR_CHECK;
            String rightVal = right->runString(ctx);
            return compare.test(leftVal,rightVal);
         }
         case compDynamic:
         {
            Dynamic leftVal(left->runObject(ctx));
            BCR_CHECK;
            Dynamic rightVal(right->runObject(ctx));
            return compare.test(leftVal,rightVal);
         }
      }

      return 0;
   }
   #ifdef CPPIA_JIT

   static int SLJIT_FUNC stringCompare(String *s0, String *s1)
   {
      return JitLoad(s0).compare(JitLoad(s1));
   }

   static int SLJIT_FUNC dynamicCompare(hx::Object *o0, hx::Object *o1)
   {
      COMPARE compare;

      return compare.test( Dynamic(o0), Dynamic(o1) );
   }

   // Two Ints, from Int boxes or not, compare as Ints, and Ints and Floats from
   //  boxes or not compare as Floats, as hx::IsLess and the others compare them.
   //  Anything else takes dynamicCompare, with the Ints and Floats boxed as before
   JumpId genDynamicCompare(CppiaCompiler *compiler, bool inReverse, LabelId inLabel)
   {
      ExprType leftType = dynamicOperandType(left, true);
      ExprType rightType = dynamicOperandType(right, true);
      JitTemp lhs(compiler, leftType);
      left->genCode(compiler, lhs, leftType);
      JitTemp rhs(compiler, rightType);
      right->genCode(compiler, rhs, rightType);

      std::vector<JumpId> taken;
      std::vector<JumpId> notTaken;
      std::vector<JumpId> general;
      if (leftType!=etFloat && rightType!=etFloat)
      {
         std::vector<JumpId> notInt;
         genIntOperand(compiler, lhs, leftType, sJitTemp2, general, notInt);
         genIntOperand(compiler, rhs, rightType, sJitTemp1, general, notInt);
         taken.push_back( compiler->compare( (JitCompare)(inReverse ? COMPARE::reverse :COMPARE::compare),
                                             sJitTemp2.as(jtInt), sJitTemp1.as(jtInt), inLabel ) );
         notTaken.push_back( compiler->jump() );
         jumpsHere(compiler, notInt);
      }
      genFloatOperand(compiler, lhs, leftType, sJitTempF1, general);
      genFloatOperand(compiler, rhs, rightType, sJitTempF2, general);
      taken.push_back( compiler->fcompare( (JitCompare)COMPARE::fcompare, sJitTempF1, sJitTempF2, inLabel, inReverse ) );
      notTaken.push_back( compiler->jump() );

      jumpsHere(compiler, general);
      JitTemp leftObj(compiler, jtPointer);
      JitTemp rightObj(compiler, jtPointer);
      JitVal o0 = genBoxedOperand(compiler, lhs, leftType, leftObj);
      JitVal o1 = genBoxedOperand(compiler, rhs, rightType, rightObj);
      compiler->callNative( (void *)dynamicCompare, o0, o1 );
      taken.push_back( compiler->compare( inReverse ? cmpI_EQUAL : cmpI_NOT_EQUAL, sJitReturnReg.as(jtInt), (int) 0, inLabel ) );

      // Without a label to jump to, the jumps that are taken meet at one
      if (!inLabel)
      {
         notTaken.push_back( compiler->jump() );
         jumpsHere(compiler, taken);
         taken.push_back( compiler->jump() );
      }
      jumpsHere(compiler, notTaken);
      return taken.back();
   }


   JumpId genCompare(CppiaCompiler *compiler,bool inReverse,LabelId inLabel) HXCPP_OVERRIDE
   {
      switch(compareType)
      {
         case compInt:
         {
            JitTemp lhs(compiler,jtInt);
            JitVal l, r;
            genOperands(compiler, left, right, etInt, lhs, sJitTemp0.as(jtInt), sJitTemp0.as(jtInt), rightWrites, l, r);
            return compiler->compare( (JitCompare)(inReverse ? COMPARE::reverse :COMPARE::compare),
                                       l, r, inLabel );
         }

         case compFloat:
         {
            JitTemp lhs(compiler,jtFloat);
            JitVal l, r;
            genOperands(compiler, left, right, etFloat, lhs, sJitTempF0, sJitTempF0, rightWrites, l, r);
            return compiler->fcompare( (JitCompare)COMPARE::fcompare, l, r, inLabel, inReverse );
         }

         case compString:
         {
            JitTemp lhs(compiler,jtString);
            JitTemp rhs(compiler,jtString);
            left->genCode(compiler, lhs, etString);
            right->genCode(compiler, rhs, etString);
            compiler->callNative( (void *)stringCompare, lhs, rhs );
            return compiler->compare( (JitCompare)(inReverse ? COMPARE::reverse :COMPARE::compare),
                                       sJitReturnReg, (int) 0, inLabel );
         }
         case compDynamic:
            return genDynamicCompare(compiler, inReverse, inLabel);


         default:
            left->genCode(compiler, sJitTemp0, etObject);
            right->genCode(compiler, sJitTemp0, etObject);
      }
      return 0;
   }

   #endif
};


#define DEFINE_COMPARE_OP(name,OP,COMP,REVERSE,FCOMP,FREVERSE) \
struct name \
{ \
   enum { compare = COMP, reverse=REVERSE }; \
   enum { fcompare = FCOMP, freverse=FREVERSE }; \
   template<typename T> \
   inline bool test(const T &left, const T&right) \
   { \
      return OP(left,right); \
   } \
};

#ifdef CPPIA_JIT
DEFINE_COMPARE_OP(CompareLess, hx::IsLess,      cmpI_SIG_LESS,         cmpI_SIG_GREATER_EQUAL, cmpD_LESS,cmpD_GREATER_EQUAL);
DEFINE_COMPARE_OP(CompareLessEq, hx::IsLessEq,   cmpI_SIG_LESS_EQUAL,   cmpI_SIG_GREATER,       cmpD_LESS_EQUAL,cmpD_GREATER);
DEFINE_COMPARE_OP(CompareGreater, hx::IsGreater,   cmpI_SIG_GREATER,      cmpI_SIG_LESS_EQUAL,    cmpD_GREATER, cmpD_LESS_EQUAL);
DEFINE_COMPARE_OP(CompareGreaterEq, hx::IsGreaterEq ,cmpI_SIG_GREATER_EQUAL,cmpI_SIG_LESS,          cmpD_GREATER_EQUAL, cmpD_LESS);
DEFINE_COMPARE_OP(CompareEqual, hx::IsEq,    cmpI_EQUAL,            cmpI_NOT_EQUAL,         cmpD_EQUAL, cmpD_NOT_EQUAL);
DEFINE_COMPARE_OP(CompareNotEqual, hx::IsNotEq, cmpI_NOT_EQUAL,        cmpI_EQUAL,             cmpD_NOT_EQUAL, cmpD_EQUAL);
#else
DEFINE_COMPARE_OP(CompareLess, hx::IsLess ,0,0,0,0);
DEFINE_COMPARE_OP(CompareLessEq, hx::IsLessEq,0,0,0,0);
DEFINE_COMPARE_OP(CompareGreater, hx::IsGreater ,0,0,0,0);
DEFINE_COMPARE_OP(CompareGreaterEq, hx::IsGreaterEq,0,0,0,0);
DEFINE_COMPARE_OP(CompareEqual,hx::IsEq,0,0,0,0);
DEFINE_COMPARE_OP(CompareNotEqual,hx::IsNotEq,0,0,0,0);
#endif



// The text of a __cppia_call_types resource: "1 <count> <type id>...", ASCII
//  decimal numbers apart by white space. A format version, 1, the number of the
//  module's CALLs, and each one's result type id, in the order they were written.
//  False for anything else: another version, another count, a type the module
//  does not have, or text that is not that
static bool readCallTypes(const unsigned char *inData, int inLength, size_t inCalls,
                          size_t inTypes, std::vector<int> &outIds)
{
   const unsigned char *p = inData;
   const unsigned char *end = inData + (inLength>0 ? inLength : 0);
   std::vector<int> values;
   while(true)
   {
      while(p<end && (*p==' ' || *p=='\t' || *p=='\r' || *p=='\n'))
         p++;
      if (p==end)
         break;
      if (*p<'0' || *p>'9' || values.size()>=inCalls+2)
         return false;
      int value = 0;
      while(p<end && *p>='0' && *p<='9')
      {
         if (value>(0x7fffffff-9)/10)
            return false;
         value = value*10 + (*p++ - '0');
      }
      values.push_back(value);
   }
   if (values.size()!=inCalls+2 || values[0]!=1 || (size_t)values[1]!=inCalls)
      return false;
   for(size_t i=2;i<values.size();i++)
      if ((size_t)values[i]>=inTypes)
         return false;
   outIds.assign(values.begin()+2, values.end());
   return true;
}

void applyCallTypes(CppiaModule &inModule)
{
   std::vector<CppiaExpr *> calls;
   calls.swap(inModule.closureCalls);
   for(size_t r=0;r<inModule.resources.size();r++)
   {
      const hx::Resource &resource = inModule.resources[r];
      if (!resource.mData || resource.mName!=HX_CSTRING("__cppia_call_types"))
         continue;
      std::vector<int> ids;
      if (readCallTypes(resource.mData, resource.mDataLength, calls.size(), inModule.types.size(), ids))
         for(size_t c=0;c<calls.size();c++)
            ((Call *)calls[c])->resultTypeId = ids[c];
      return;
   }
}

// The function literal inVar always holds a closure of: a local declared with
//  one and never written again, or a closure's copy of such a local that the
//  closure never writes, as a closure has its own copy of each variable it uses.
//  Null for any other: an argument, a variable declared otherwise or written
//  again, a loop's or a catch's variable
static ScriptCallable *literalOf(CppiaStackVar *inVar)
{
   while(inVar && inVar->captured)
   {
      if (inVar->writes!=0)
         return 0;
      inVar = inVar->captured;
   }
   return inVar && inVar->writes==1 ? inVar->literal : 0;
}

void resolveLocalCalls(CppiaModule &inModule)
{
   std::vector<CppiaModule::LocalCall> calls;
   calls.swap(inModule.localCalls);
   // The debugger can write any local
   #if !defined(HXCPP_DEBUGGER) && !defined(HXCPP_STACK_SCRIPTABLE)
   for(size_t c=0;c<calls.size();c++)
      *calls[c].target = literalOf(calls[c].var);
   #endif
}

CppiaExpr *createCppiaExpr(CppiaStream &stream)
{
   int fileId = stream.getFileId();
   int line = stream.getLineId();
   std::string tok = stream.getToken();
   //DBGLOG(" expr %s\n", tok.c_str() );

   CppiaExpr *result = 0;
   if (tok=="FUN")
      result = new ScriptCallable(stream);
   else if (tok=="BLOCK")
      result = new BlockExpr(stream);
   else if (tok=="IFELSE")
      result = new IfElseExpr(stream);
   else if (tok=="IF")
      result = new IfExpr(stream);
   else if (tok=="ISNULL")
      result = new CppiaIsNull(stream);
   else if (tok=="NOTNULL")
      result = new CppiaIsNotNull(stream);
   else if (tok=="CALLSTATIC")
      result = new CallStatic(stream);
   else if (tok=="CALLTHIS")
      result = new CallMember(stream,callThis);
   else if (tok=="CALLSUPERNEW")
      result = new CallMember(stream,callSuperNew);
   else if (tok=="CALLSUPER")
      result = new CallMember(stream,callSuper);
   else if (tok=="CALLMEMBER")
      result = new CallMember(stream,callObject);
   else if (tok=="CALLGLOBAL")
      result = new CallGlobal(stream);
   else if (tok=="true")
      result = new DataVal<bool>(true);
   else if (tok=="false")
      result = new DataVal<bool>(false);
   else if (tok=="s")
      result = new StringVal(stream.getStringId());
   else if (tok=="f")
      // Locale-independent - a host setlocale must not change how cppia
      // float constants parse
      result = new DataVal<Float>(_hx_strtod_c_locale( stream.module->strings[stream.getStringId()].out_str() ));
   else if (tok=="i")
      result = new DataVal<int>(stream.getInt());
   else if (tok=="POSINFO")
      result = new PosInfo(stream);
   else if (tok=="VAR")
      result = new VarRef(stream);
   else if (tok=="WHILE")
      result = new WhileExpr(stream);
   else if (tok=="FOR")
      result = new ForExpr(stream);
   else if (tok=="RETVAL")
      result = new RetVal(stream,true);
   else if (tok=="RETURN")
      result = new RetVal(stream,false);
   else if (tok=="THROW")
      result = new ThrowExpr(stream);
   else if (tok=="CALL")
      result = new Call(stream);
   else if (tok=="FLINK")
      result = new GetFieldByLinkage(stream,false);
   else if (tok=="THIS")
      result = new ThisExpr(stream);
   else if (tok=="CLASSOF")
      result = new ClassOfExpr(stream);
   else if (tok=="FTHISINST")
      result = new GetFieldByLinkage(stream,true);
   else if (tok=="FNAME")
      result = new GetFieldByName(stream,false);
   else if (tok=="FSTATIC")
      result = new GetFieldByName(stream,false,true);
   else if (tok=="FTHISNAME")
      result = new GetFieldByName(stream,true);
   else if (tok=="FENUM")
      result = createEnumField(stream,false);
   else if (tok=="CREATEENUM")
      result = createEnumField(stream,true);
   else if (tok=="NULL")
      result = new NullVal();
   else if (tok=="TVARS")
      result = new TVars(stream);
   else if (tok=="NEW")
      result = new NewExpr(stream);
   else if (tok=="ARRAYI")
      result = new ArrayIExpr(stream);
   else if (tok=="ENUMI")
      result = new EnumIExpr(stream);
   else if (tok=="ADEF")
      result = new ArrayDef(stream);
   else if (tok=="OBJDEF")
      result = new ObjectDef(stream);
   else if (tok=="TOINTERFACE")
      result = new ToInterface(stream,false);
   else if (tok=="TOINTERFACEARRAY")
      result = new ToInterface(stream,true);
   else if (tok=="CAST")
      result = new CastExpr(stream,castDynamic);
   else if (tok=="TCAST")
      result = new CastExpr(stream,castInstance);
   else if (tok=="NOCAST")
      result = new CastExpr(stream,castNOP);
   else if (tok=="CASTINT")
      result = new CastExpr(stream,castInt);
   else if (tok=="CASTBOOL")
      result = new CastExpr(stream,castBool);
   else if (tok=="TODYNARRAY")
      result = new CastExpr(stream,castDynArray);
   else if (tok=="TODATAARRAY")
      result = new CastExpr(stream,castDataArray);
   else if (tok=="SWITCH")
      result = new SwitchExpr(stream);
   else if (tok=="TRY")
      result = new TryExpr(stream);
   else if (tok=="BREAK")
      result = new FlagBreak(bcrBreak);
   else if (tok=="CONTINUE")
      result = new FlagBreak(bcrContinue);
   // Uniops..
   else if (tok=="NEG")
      result = new OpNeg(stream);
   else if (tok=="++")
      result = new CrementExpr(stream,coPreInc);
   else if (tok=="+++")
      result = new CrementExpr(stream,coPostInc);
   else if (tok=="--")
      result = new CrementExpr(stream,coPreDec);
   else if (tok=="---")
      result = new CrementExpr(stream,coPostDec);
   // Arithmetic
   else if (tok=="+")
      result = new OpAdd(stream);
   else if (tok=="*")
      result = new OpMult(stream);
   else if (tok=="/")
      result = new OpDiv(stream);
   else if (tok=="-")
      result = new OpSub(stream);
   else if (tok=="&")
      result = new BitAnd(stream);
   else if (tok=="|")
      result = new BitOr(stream);
   else if (tok=="^")
      result = new BitXOr(stream);
   else if (tok=="<<")
      result = new BitShiftL(stream);
   else if (tok==">>")
      result = new BitShiftR(stream);
   else if (tok==">>>")
      result = new BitUSR(stream);
   else if (tok=="%")
      result = new OpMod(stream);
   // Arithmetic =
   else if (tok=="SET")
      result = new SetExpr(stream,aoSet);
   else if (tok=="+=")
      result = new SetExpr(stream,aoAdd);
   else if (tok=="*=")
      result = new SetExpr(stream,aoMult);
   else if (tok=="/=")
      result = new SetExpr(stream,aoDiv);
   else if (tok=="-=")
      result = new SetExpr(stream,aoSub);
   else if (tok=="&=")
      result = new SetExpr(stream,aoAnd);
   else if (tok=="|=")
      result = new SetExpr(stream,aoOr);
   else if (tok=="^=")
      result = new SetExpr(stream,aoXOr);
   else if (tok=="<<=")
      result = new SetExpr(stream,aoShl);
   else if (tok==">>=")
      result = new SetExpr(stream,aoShr);
   else if (tok==">>>=")
      result = new SetExpr(stream,aoUShr);
   else if (tok=="%=")
      result = new SetExpr(stream,aoMod);
   // Comparison
   else if (tok=="<")
      result = new OpCompare<CompareLess>(stream);
   else if (tok=="<=")
      result = new OpCompare<CompareLessEq>(stream);
   else if (tok==">")
      result = new OpCompare<CompareGreater>(stream);
   else if (tok==">=")
      result = new OpCompare<CompareGreaterEq>(stream);
   else if (tok=="==")
      result = new OpCompare<CompareEqual>(stream);
   else if (tok=="!=")
      result = new OpCompare<CompareNotEqual>(stream);
   // Logical
   else if (tok=="!")
      result = new OpNot(stream);
   else if (tok=="&&")
      result = new OpAnd(stream);
   else if (tok=="||")
      result = new OpOr(stream);
   else if (tok=="~")
      result = new BitNot(stream);

   if (!result)
      throw "invalid expression";

   stream.module->setDebug(result, fileId, line);


   return result;
}

// --- TypeData -------------------------

TypeData::TypeData(String inModule)
{
   Array<String> parts = inModule.split(HX_CSTRING("::"));
   if (parts[0].length==0)
      parts->shift();
   name = parts->join(HX_CSTRING("."));
   cppiaClass = 0;
   haxeClass = null();
   haxeBase = 0;
   linked = false;
   arrayType = arrNotArray;
   expressionType = etObject;
   interfaceBase = 0;
   isInterface = false;
   isDynamic = name == HX_CSTRING("Dynamic");
   isFloat = name == HX_CSTRING("Float");
}
void TypeData::mark(hx::MarkContext *__inCtx)
{
   HX_MARK_MEMBER(name);
   HX_MARK_MEMBER(haxeClass);
   if (cppiaClass)
      cppiaClassMark(cppiaClass,__inCtx);
}

#ifdef HXCPP_VISIT_ALLOCS
void TypeData::visit(hx::VisitContext *__inCtx)
{
   HX_VISIT_MEMBER(name);
   HX_VISIT_MEMBER(haxeClass);
   if (cppiaClass)
      cppiaClassVisit(cppiaClass,__inCtx);
}
#endif



void TypeData::link(CppiaModule &inModule)
{
   if (linked)
      return;

   linked = true;

   TypeData *cppiaSuperType = 0;
   if (cppiaClass && cppiaClass->superId)
   {
     cppiaSuperType = inModule.types[cppiaClass->superId];
     cppiaSuperType->link(inModule);
   }

   if (name.length>0)
   {
      haxeClass = hx::Class_obj::Resolve(name);
      int scriptId = getScriptId(haxeClass);
      if (scriptId>0 && scriptId!=inModule.scriptId)
      {
         DBGLOG("Reference to old script %s - ignoring\n", haxeClass.mPtr->mName.out_str());
         haxeClass.mPtr = 0;
      }
      DBGLOG("Link %s, haxe=%s\n", name.out_str(), haxeClass.mPtr ? haxeClass.mPtr->mName.out_str() : "?" );
      if (!haxeClass.mPtr && !cppiaClass && name==HX_CSTRING("int"))
      {
         name = HX_CSTRING("Int");
         haxeClass = hx::Class_obj::Resolve(name);
      }
      if (!haxeClass.mPtr && !cppiaClass && name==HX_CSTRING("bool"))
      {
         name = HX_CSTRING("Bool");
         haxeClass = hx::Class_obj::Resolve(name);
      }
      if (!haxeClass.mPtr && !cppiaClass && (name==HX_CSTRING("float") || name==HX_CSTRING("double")))
      {
         name = HX_CSTRING("Float");
         haxeClass = hx::Class_obj::Resolve(name);
      }

      DBGLOG(" link type '%s' %s ", name.out_str(), haxeClass.mPtr ? "native" : "script" );
      interfaceBase = HaxeNativeInterface::findInterface(name.utf8_str());
      isInterface = interfaceBase || (cppiaClass && cppiaClass->isInterface);

      if (!haxeClass.mPtr && name.substr(0,6)==HX_CSTRING("Array.") || name==HX_CSTRING("Array") )
      {
         haxeClass = hx::Class_obj::Resolve(HX_CSTRING("Array"));
         if (name.length==5)
            arrayType = arrAny;
         else
         {
            String t = name.substr(6,null());

            if (t==HX_CSTRING("int"))
               arrayType = arrInt;
            else if (t==HX_CSTRING("bool"))
               arrayType = arrBool;
            else if (t==HX_CSTRING("Float") || t==HX_CSTRING("double"))
               arrayType = arrFloat;
            else if (t==HX_CSTRING("float"))
               arrayType = arrFloat32;
            else if (t==HX_CSTRING("String"))
               arrayType = arrString;
            else if (t==HX_CSTRING("unsigned char"))
               arrayType = arrUnsignedChar;
            else if (t==HX_CSTRING("Any"))
               arrayType = arrAny;
            else if (t==HX_CSTRING("Object") || t==HX_CSTRING(".cpp.Int64"))
               arrayType = arrObject;
            else
            {
               throw (HX_CSTRING("Unknown array type:") + t).utf8_str();
            }
         }

         DBGLOG("array type %d\n",arrayType);
      }
      else if (!haxeClass.mPtr && cppiaSuperType)
      {
         haxeBase = cppiaSuperType->haxeBase;
         haxeClass.mPtr = cppiaSuperType->haxeClass.mPtr;
         DBGLOG("extends %s\n", cppiaSuperType->name.out_str());
      }
      else if (!haxeClass.mPtr)
      {
         haxeBase = isInterface ? 0 : HaxeNativeClass::hxObject();

         /*
         if (!isInterface && (*sScriptRegistered)[name.utf8_str()])
         {
            CPPIALOG("Base class %s\n", name.out_str());
            (*sScriptRegistered)[name.utf8_str()]->dump();
            throw "New class, but with existing def";
         }
         */
         DBGLOG(isInterface ? "interface base\n" : "base\n");
      }
      else
      {
         haxeBase = HaxeNativeClass::findClass(name.utf8_str());
         if (!haxeBase)
         {
            if (isInterface)
            {
               DBGLOG("interface base\n");
               haxeBase = 0;
            }
            else
            {
               DBGLOG("assumed base (todo - register)\n");
               haxeBase = HaxeNativeClass::hxObject();
            }
         }
         else
         {
            DBGLOG("\n");
         }
      }

      if (name==HX_CSTRING("Void"))
         expressionType = etVoid;
      else if (name==HX_CSTRING("Null"))
         expressionType = etNull;
      else if (name==HX_CSTRING("String"))
         expressionType = etString;
      else if (name==HX_CSTRING("Float"))
         expressionType = etFloat;
      else if (name==HX_CSTRING("Int") || name==HX_CSTRING("Bool"))
         expressionType = etInt;
      else
         expressionType = etObject;
   }
   else
   {
      haxeBase = HaxeNativeClass::hxObject();
      haxeClass = hx::Class_obj::Resolve(HX_CSTRING("Dynamic"));
      expressionType = etObject;
   }
}



} // end namespace hx



