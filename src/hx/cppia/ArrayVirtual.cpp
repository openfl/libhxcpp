#include <hxcpp.h>
#include "Cppia.h"

namespace hx
{


#define BasePtr(x) x
typedef cpp::VirtualArray_obj ArrayAnyImpl;
#define CALL(x) x

// A script may give an unsafe set any position, as Vector does not check one:
//  outside the array it is dropped, and the array does not grow
static inline bool canSetUnsafe(ArrayAnyImpl *inArray, int inIndex)
{
   return inIndex>=0 && inIndex<inArray->get_length();
}

#ifdef CPPIA_JIT
static hx::Object * SLJIT_FUNC objGetItem(hx::Object *inObj, int inIndex)
{
   return inObj->__GetItem(inIndex).mPtr;
}
static int SLJIT_FUNC arrayContains(ArrayAnyImpl *inObj, hx::Object *inValue)
{
   return inObj->contains(inValue);
}
static int SLJIT_FUNC arrayRemove(ArrayAnyImpl *inObj, hx::Object *inValue)
{
   return inObj->remove(inValue);
}
static hx::Object * SLJIT_FUNC arrayConcat(ArrayAnyImpl *inObj, hx::Object *inValue)
{
   TRY_NATIVE
   return inObj->concat(Dynamic(inValue)).mPtr;
   CATCH_NATIVE
   return 0;
}
// These throw for a size or range the array cannot take: the exception becomes
//  the script's pending one, which the code after the call checks
static void SLJIT_FUNC arraySetSizeExact(ArrayAnyImpl *inObj, int inSize)
{
   TRY_NATIVE
   inObj->__SetSizeExact(inSize);
   CATCH_NATIVE
}
static void SLJIT_FUNC arrayResize(ArrayAnyImpl *inObj, int inSize)
{
   TRY_NATIVE
   inObj->resize(inSize);
   CATCH_NATIVE
}


static hx::Object * SLJIT_FUNC arraySplice(ArrayAnyImpl *inObj, hx::Object *a0, hx::Object *a1)
{
   return inObj->splice( Dynamic(a0), Dynamic(a1) ).mPtr;
}
static hx::Object * SLJIT_FUNC arraySlice(ArrayAnyImpl *inObj, hx::Object *a0, hx::Object *a1)
{
   return inObj->slice( Dynamic(a0), Dynamic(a1) ).mPtr;
}
static hx::Object * SLJIT_FUNC arrayPop(ArrayAnyImpl *inObj)
{
   return inObj->pop().mPtr;
}
static hx::Object * SLJIT_FUNC arrayShift(ArrayAnyImpl *inObj)
{
   return inObj->shift().mPtr;
}

static void SLJIT_FUNC runSort( ArrayAnyImpl *inArray, hx::Object *inFunc)
{
   TRY_NATIVE
   inArray->sort( Dynamic(inFunc) );
   CATCH_NATIVE
}
static void SLJIT_FUNC runReverse( ArrayAnyImpl *inArray)
{
   inArray->reverse();
}

static hx::Object * SLJIT_FUNC runCopy( ArrayAnyImpl *inArray)
{
   return (inArray->copy()).mPtr;
}



static void SLJIT_FUNC runJoin( ArrayAnyImpl *inArray, String *ioValue)
{
   TRY_NATIVE
   JitStore(ioValue, inArray->join( JitLoad(ioValue) ));
   CATCH_NATIVE
}



static int SLJIT_FUNC arrayPushInt( ArrayAnyImpl *inArray, int inVal)
{
   TRY_NATIVE
   return inArray->push(inVal);
   CATCH_NATIVE
   return 0;
}
static int SLJIT_FUNC arrayPushObject( ArrayAnyImpl *inArray, hx::Object *inVal)
{
   TRY_NATIVE
   return inArray->push(Dynamic(inVal));
   CATCH_NATIVE
   return 0;
}
static int SLJIT_FUNC arrayPushFloat( ArrayAnyImpl *inArray, double *inVal)
{
   TRY_NATIVE
   return inArray->push(JitLoad(inVal));
   CATCH_NATIVE
   return 0;
}
static int SLJIT_FUNC arrayPushString( ArrayAnyImpl *inArray, String *inVal)
{
   TRY_NATIVE
   return inArray->push(JitLoad(inVal));
   CATCH_NATIVE
   return 0;
}



template<bool UNSAFE>
static int SLJIT_FUNC arraySetInt( ArrayAnyImpl *inArray, int inIndex, int inVal)
{
   TRY_NATIVE
   if (!UNSAFE || canSetUnsafe(inArray,inIndex))
      inArray->set(inIndex,inVal);
   return inVal;
   CATCH_NATIVE
   return 0;
}
template<bool UNSAFE>
static hx::Object * SLJIT_FUNC arraySetObject( ArrayAnyImpl *inArray, int inIndex, hx::Object *inVal)
{
   TRY_NATIVE
   if (!UNSAFE || canSetUnsafe(inArray,inIndex))
      inArray->set(inIndex,Dynamic(inVal));
   return inVal;
   CATCH_NATIVE
   return 0;
}
template<bool UNSAFE>
static void SLJIT_FUNC arraySetFloat( ArrayAnyImpl *inArray, int inIndex, double *inVal)
{
   TRY_NATIVE
   if (!UNSAFE || canSetUnsafe(inArray,inIndex))
      inArray->set(inIndex,JitLoad(inVal));
   CATCH_NATIVE
}
template<bool UNSAFE>
static void SLJIT_FUNC arraySetString( ArrayAnyImpl *inArray, int inIndex, String *inVal)
{
   TRY_NATIVE
   if (!UNSAFE || canSetUnsafe(inArray,inIndex))
      inArray->set(inIndex,JitLoad(inVal));
   CATCH_NATIVE
}



static void SLJIT_FUNC arrayUnshiftInt( ArrayAnyImpl *inArray, int inVal)
{
   TRY_NATIVE
   inArray->unshift(inVal);
   CATCH_NATIVE
}
static void SLJIT_FUNC arrayUnshiftObject( ArrayAnyImpl *inArray, hx::Object *inVal)
{
   TRY_NATIVE
   inArray->unshift(Dynamic(inVal));
   CATCH_NATIVE
}
static void SLJIT_FUNC arrayUnshiftFloat( ArrayAnyImpl *inArray, double *inVal)
{
   TRY_NATIVE
   inArray->unshift(JitLoad(inVal));
   CATCH_NATIVE
}

static void SLJIT_FUNC arrayUnshiftString( ArrayAnyImpl *inArray, String *inVal)
{
   TRY_NATIVE
   inArray->unshift(JitLoad(inVal));
   CATCH_NATIVE
}


static void SLJIT_FUNC runBlit( JitMultiArg *inArgs)
{
    // this, inDestElement, inSourceArray, inSourceElement, inElementCount
    TRY_NATIVE
    ArrayAnyImpl *dest = (ArrayAnyImpl *)inArgs[0].obj;
    ArrayAnyImpl *src = (ArrayAnyImpl *)inArgs[2].obj;
    dest->blit( inArgs[1].ival, src, inArgs[3].ival, inArgs[4].ival );
    CATCH_NATIVE
}



#endif



template<int FUNC,int OP>
struct ArrayBuiltinAny : public ArrayBuiltinBase
{
   bool unsafe;

   ArrayBuiltinAny(CppiaExpr *inSrc, CppiaExpr *inThisExpr, Expressions &ioExpressions, bool inUnsafe=false)
      : ArrayBuiltinBase(inSrc,inThisExpr,ioExpressions,arrAny)
   {
      unsafe = inUnsafe;
   }
   const char *getName() HXCPP_OVERRIDE { return gArrayFuncNames[FUNC]; }

   // a[i] op= val and ++ and --, for the interpreter and the JIT alike
   static Dynamic applyAssign(Dynamic orig, Dynamic val, bool inKnownNumber)
   {
      switch(OP)
      {
         case aoAdd: return addDynamics(orig, val, inKnownNumber);
         case aoMult: return orig * val;
         case aoDiv: return orig / val;
         case aoSub: return orig - val;
         // A null counts as 0, as in compiled code
         case aoAnd: return (int)orig & (int)val;
         case aoOr: return (int)orig | (int)val;
         case aoXOr: return (int)orig ^ (int)val;
         case aoShl: return (int)orig << (int)val;
         case aoShr: return (int)orig >> (int)val;
         case aoUShr: return hx::UShr(orig,val);
         case aoMod: return orig % val;
         default: return val;
      }
   }

   static Dynamic applyCrement(ArrayAnyImpl *thisVal, int i)
   {
      if (OP==coPreInc)
         return thisVal->__SetItem(i, thisVal->__GetItem(i) + 1);
      if (OP==coPreDec)
         return thisVal->__SetItem(i, thisVal->__GetItem(i) - 1);

      Dynamic result = thisVal->__GetItem(i);
      if (OP==coPostDec)
         thisVal->__SetItem(i, thisVal->__GetItem(i) - 1);
      if (OP==coPostInc)
         thisVal->__SetItem(i, thisVal->__GetItem(i) + 1);
      return result;
   }

   int  runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (FUNC==afPush)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_CHECK;
         CPPIA_CHECK(thisVal);
         hx::Object * val = args[0]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(push)(Dynamic(val));
      }
      if (FUNC==afContains)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_CHECK;
         CPPIA_CHECK(thisVal);
         hx::Object * val = args[0]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(contains)(val);
      }
      if (FUNC==afRemove)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_CHECK;
         CPPIA_CHECK(thisVal);
         hx::Object * val = args[0]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(remove)(val);
      }
      if (FUNC==afIndexOf)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_CHECK;
         CPPIA_CHECK(thisVal);
         Dynamic a0 = args[0]->runObject(ctx);
         BCR_CHECK;
         hx::Object *a1 = args[1]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(indexOf)( a0, a1 );
      }
      if (FUNC==afLastIndexOf)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_CHECK;
         CPPIA_CHECK(thisVal);
         Dynamic a0 = args[0]->runObject(ctx);
         BCR_CHECK;
         hx::Object *a1 = args[1]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(lastIndexOf)( a0, a1 );
      }

      return Dynamic( runObject(ctx) );
   }

   // Only the calls that give an Int may go through runInt: an element, or
   //  what pop and shift give, read as an Int lost its fraction and any value
   //  past the Int range. A null is 0, as a Dynamic read as a Float is
   Float runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (inlineGetType()==etInt)
         return runInt(ctx);
      hx::Object *obj = runObject(ctx);
      return obj ? obj->__ToDouble() : 0.0;
   }


   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (FUNC==afJoin)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_CHECK;
         CPPIA_CHECK(thisVal);
         Dynamic a0 = args[0]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(join)( a0 );
      }

      if (FUNC==afToString)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_CHECK;
         CPPIA_CHECK(thisVal);
         return thisVal->toString();
      }

      hx::Object *obj = runObject(ctx);
      return obj ? obj->toString() : ::String();
   }

   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (FUNC==afContains || FUNC==afRemove)
         return Dynamic((bool)runInt(ctx)).mPtr;

      if (FUNC==afPush || FUNC==afIndexOf || FUNC==afLastIndexOf)
         return Dynamic(runInt(ctx)).mPtr;

      if (FUNC==afJoin || FUNC==afToString)
         return Dynamic(runString(ctx)).mPtr;

      if (FUNC==afSort || FUNC==afInsert || FUNC==afUnshift || FUNC==af__SetSizeExact || FUNC==afBlit ||
          FUNC==afReverse || FUNC==afResize)
      {
         runVoid(ctx);
         return 0;
      }


      ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
      BCR_CHECK;
      CPPIA_CHECK(thisVal);

      if (FUNC==af__get)
      {
         int idx = args[0]->runInt(ctx);
         BCR_CHECK;
         return thisVal->__GetItem(idx).mPtr;
      }
      if (FUNC==af__set)
      {
         int i = args[0]->runInt(ctx);
         BCR_CHECK;
         if (OP==aoSet)
         {
            Dynamic val = args[1]->runObject(ctx);
            BCR_CHECK;
            if (unsafe && !canSetUnsafe(thisVal,i))
               return val.mPtr;
            return thisVal->__SetItem(i, val).mPtr;
         }

         // Null for an item that is null or past the end, which is not an error
         Dynamic orig = thisVal->__GetItem(i);

         Dynamic val = args[1]->runObject(ctx);
         BCR_CHECK;
         val = applyAssign(orig, val, isKnownNumber(args[1]));
         return thisVal->__SetItem(i,val).mPtr;
      }
      if (FUNC==af__crement)
      {
         int i = args[0]->runInt(ctx);
         BCR_CHECK;
         return applyCrement(thisVal, i).mPtr;
      }

      if (FUNC==afPop)
      {
         return thisVal->CALL(pop)().mPtr;
      }
      if (FUNC==afShift)
      {
         return thisVal->CALL(shift)().mPtr;
      }

      if (FUNC==afConcat)
      {
         Dynamic val = args[0]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(concat)(val).mPtr;
      }
      if (FUNC==afCopy)
      {
         return thisVal->CALL(copy)().mPtr;
      }
      if (FUNC==afSplice)
      {
         Dynamic pos = args[0]->runObject(ctx);
         BCR_CHECK;
         Dynamic end = args[1]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(splice)(pos,end).mPtr;
      }
      if (FUNC==afSlice)
      {
         Dynamic pos = args[0]->runObject(ctx);
         BCR_CHECK;
         Dynamic end = args[1]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(slice)(pos,end).mPtr;
      }
      if (FUNC==afMap)
      {
         Dynamic a0 = args[0]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(map)(a0).mPtr;
      }
      if (FUNC==afFilter)
      {
         Dynamic a0 = args[0]->runObject(ctx);
         BCR_CHECK;
         return thisVal->CALL(filter)(a0).mPtr;
      }

      if (FUNC==afIterator)
      {
         return thisVal->CALL(iterator)().mPtr;
      }
      if (FUNC==afKeyValueIterator)
      {
         return thisVal->CALL(keyValueIterator)().mPtr;
      }

      return 0;
   }
   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (FUNC==afSort)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_VCHECK;
         CPPIA_CHECK(thisVal);
         Dynamic a0 = args[0]->runObject(ctx);
         BCR_VCHECK;

         thisVal->CALL(sort)(a0);
         return;
      }
      if (FUNC==afInsert)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_VCHECK;
         CPPIA_CHECK(thisVal);
         Dynamic pos = args[0]->runObject(ctx);
         BCR_VCHECK;
         Dynamic val = args[1]->runObject(ctx);
         BCR_VCHECK;
         thisVal->CALL(insert)(pos, val);
         return;
      }
      if (FUNC==afUnshift)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_VCHECK;
         CPPIA_CHECK(thisVal);
         Dynamic val = args[0]->runObject(ctx);
         BCR_VCHECK;
         thisVal->CALL(unshift)(val);
         return;
      }
      if (FUNC==af__SetSizeExact)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_VCHECK;
         CPPIA_CHECK(thisVal);
         int size = args[0]->runInt(ctx);
         BCR_VCHECK;
         thisVal->__SetSizeExact(size);
         return;
      }
      if (FUNC==afResize)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_VCHECK;
         CPPIA_CHECK(thisVal);
         int size = args[0]->runInt(ctx);
         BCR_VCHECK;
         thisVal->CALL(resize)(size);
         return;
      }
      if (FUNC==afReverse)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_VCHECK;
         CPPIA_CHECK(thisVal);
         thisVal->CALL(reverse)();
         return;
      }
      if (FUNC==afBlit)
      {
         ArrayAnyImpl *thisVal = (ArrayAnyImpl *)thisExpr->runObject(ctx);
         BCR_VCHECK;
         CPPIA_CHECK(thisVal);
         int destElem = args[0]->runInt(ctx);
         BCR_VCHECK;
         Dynamic srcArray = args[1]->runObject(ctx);
         BCR_VCHECK;
         int srcElem = args[2]->runInt(ctx);
         BCR_VCHECK;
         int elemCount = args[3]->runInt(ctx);
         BCR_VCHECK;
         thisVal->blit(destElem, srcArray, srcElem, elemCount);
         return;
      }


      switch(inlineGetType())
      {
         case etString:
            runString(ctx);
            return;
         case etInt:
            runInt(ctx);
            return;
         default:
            runObject(ctx);
      }
   }

   CppiaExpr   *makeSetter(AssignOp op,CppiaExpr *inValue) HXCPP_OVERRIDE
   {
      if (FUNC==af__get)
      {
         args.push_back(inValue);
         CppiaExpr *replace = 0;

         switch(op)
         {
            case aoSet:
               replace = new ArrayBuiltinAny<af__set,aoSet>(this,thisExpr,args);
               break;
            case aoAdd:
               replace = new ArrayBuiltinAny<af__set,aoAdd>(this,thisExpr,args);
               break;
            case aoMult:
               replace = new ArrayBuiltinAny<af__set,aoMult>(this,thisExpr,args);
               break;
            case aoDiv:
               replace = new ArrayBuiltinAny<af__set,aoDiv>(this,thisExpr,args);
               break;
            case aoSub:
               replace = new ArrayBuiltinAny<af__set,aoSub>(this,thisExpr,args);
               break;
            case aoAnd:
               replace = new ArrayBuiltinAny<af__set,aoAnd>(this,thisExpr,args);
               break;
            case aoOr:
               replace = new ArrayBuiltinAny<af__set,aoOr>(this,thisExpr,args);
               break;
            case aoXOr:
               replace = new ArrayBuiltinAny<af__set,aoXOr>(this,thisExpr,args);
               break;
            case aoShl:
               replace = new ArrayBuiltinAny<af__set,aoShl>(this,thisExpr,args);
               break;
            case aoShr:
               replace = new ArrayBuiltinAny<af__set,aoShr>(this,thisExpr,args);
               break;
            case aoUShr:
               replace = new ArrayBuiltinAny<af__set,aoUShr>(this,thisExpr,args);
               break;
            case aoMod:
               replace = new ArrayBuiltinAny<af__set,aoMod>(this,thisExpr,args);
               break;
      
            default: ;
               printf("make setter %d\n", op);
               throw "setter not implemented";
         }

         delete this;
         return replace;
      }
      return 0;
   }

   CppiaExpr   *makeCrement(CrementOp inOp) HXCPP_OVERRIDE
   {
      if (FUNC==af__get)
      {
         CppiaExpr *replace = 0;

         switch(inOp)
         {
            case coPreInc :
               replace = new ArrayBuiltinAny<af__crement,coPreInc>(this,thisExpr,args);
               break;
            case coPostInc :
               replace = new ArrayBuiltinAny<af__crement,coPostInc>(this,thisExpr,args);
               break;
            case coPreDec :
               replace = new ArrayBuiltinAny<af__crement,coPreDec>(this,thisExpr,args);
               break;
            case coPostDec :
               replace = new ArrayBuiltinAny<af__crement,coPostDec>(this,thisExpr,args);
               break;
            default:
               return 0;
         }
         return replace;
      }
      return 0;
   }


   inline ExprType inlineGetType()
   {
      switch(FUNC)
      {
         case afJoin:
         case afToString:
            return etString;

         case afSort:
         case afInsert:
         case afUnshift:
         case af__SetSizeExact:
         case afBlit:
         case afReverse:
         case afResize:
            return etVoid;

         case afPush:
         case afContains:
         case afRemove:
         case afIndexOf:
         case afLastIndexOf:
            return etInt;

         default:
            return etObject;
      }

      return etObject;
   }
   ExprType getType() HXCPP_OVERRIDE { return inlineGetType(); }

   bool isBoolInt() HXCPP_OVERRIDE { return FUNC==afRemove || FUNC==afContains; }


   #ifdef CPPIA_JIT

   static hx::Object * SLJIT_FUNC runProcess( ArrayAnyImpl *inArray, hx::Object *inFunction)
   {
      TRY_NATIVE
      if (FUNC==afMap)
      {
         return inArray->map(Dynamic(inFunction)).mPtr;
      }
      else
      {
         return inArray->filter(Dynamic(inFunction)).mPtr;
      }
      CATCH_NATIVE
      return 0;
   }

   static int SLJIT_FUNC runIndexOf( ArrayAnyImpl *inArray, hx::Object *inItem, hx::Object *inFrom)
   {
      return inArray->indexOf(inItem, inFrom);
   }

   static int SLJIT_FUNC runLastIndexOf( ArrayAnyImpl *inArray, hx::Object *inItem, hx::Object *inFrom)
   {
      return inArray->lastIndexOf(inItem, inFrom);
   }


   // Compound assignment, ++ and --, insert and toString, which the JIT did
   //  not compile: a[i] op= val stored val alone, and the others did nothing
   //  (libhxcpp #468). They work as the interpreter does
   template<bool KNOWN_NUMBER>
   static hx::Object * SLJIT_FUNC runAssign(ArrayAnyImpl *inArray, int inIndex, hx::Object *inValue)
   {
      TRY_NATIVE
      Dynamic orig = inArray->__GetItem(inIndex);
      return inArray->__SetItem(inIndex, applyAssign(orig, Dynamic(inValue), KNOWN_NUMBER)).mPtr;
      CATCH_NATIVE
      return 0;
   }

   static hx::Object * SLJIT_FUNC runCrement(ArrayAnyImpl *inArray, int inIndex)
   {
      TRY_NATIVE
      return applyCrement(inArray, inIndex).mPtr;
      CATCH_NATIVE
      return 0;
   }

   static void SLJIT_FUNC runInsert(ArrayAnyImpl *inArray, hx::Object *inPos, hx::Object *inValue)
   {
      TRY_NATIVE
      inArray->CALL(insert)(Dynamic(inPos), Dynamic(inValue));
      CATCH_NATIVE
   }

   static void SLJIT_FUNC runToString(ArrayAnyImpl *inArray, String *outValue)
   {
      TRY_NATIVE
      JitStore(outValue, inArray->toString());
      CATCH_NATIVE
   }

   // A Bool goes in boxed, as a Bool: the Int paths stored it as an Int
   static ExprType anyStoreType(CppiaExpr *inValue)
   {
      ExprType type = inValue->getType();
      return type==etInt && inValue->isBoolInt() ? etObject : type;
   }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      JitTemp thisVal(compiler,etObject);
      if (FUNC!=afBlit)
      {
         thisExpr->genCode(compiler,thisVal,etObject);
         genNullReferenceExceptionCheck(compiler, thisVal);
      }

      switch(FUNC)
      {
         case af__get:
            args[0]->genCode(compiler, sJitArg1, etInt);
            compiler->callNative( (void *)objGetItem, thisVal, sJitArg1.as(jtInt));
            compiler->convertReturnReg(etObject, inDest, destType);
            break;

         case afPop:
            compiler->callNative( (void *)arrayPop, thisVal);
            compiler->convertReturnReg(etObject, inDest, destType);
            break;

         case afShift:
            compiler->callNative( (void *)arrayShift, thisVal);
            compiler->convertReturnReg(etObject, inDest, destType);
            break;

         case afContains:
            args[0]->genCode(compiler, sJitArg1, etObject);
            compiler->callNative( (void *)arrayContains, thisVal, sJitArg1.as(jtPointer));
            compiler->convertReturnReg(etInt, inDest, destType,true);
            break;

         case afRemove:
            args[0]->genCode(compiler, sJitArg1, etObject);
            compiler->callNative( (void *)arrayRemove, thisVal, sJitArg1.as(jtPointer));
            compiler->convertReturnReg(etInt, inDest, destType,true);
            break;

         case afSplice:
            {
            JitTemp a0(compiler,etObject);
            args[0]->genCode(compiler, a0, etObject);
            args[1]->genCode(compiler, sJitArg2, etObject);
            compiler->callNative( (void *)arraySplice, thisVal, a0.as(jtPointer), sJitArg2.as(jtPointer));
            compiler->convertReturnReg(etObject, inDest, destType);
            }
            break;

         case afSlice:
            {
            JitTemp a0(compiler,etObject);
            args[0]->genCode(compiler, a0, etObject);
            args[1]->genCode(compiler, sJitArg2, etObject);
            compiler->callNative( (void *)arraySlice, thisVal, a0.as(jtPointer), sJitArg2.as(jtPointer));
            compiler->convertReturnReg(etObject, inDest, destType);
            }
            break;

         case afSort:
            {
            args[0]->genCode(compiler, sJitArg1, etObject);
            compiler->callNative( (void *)runSort, thisVal, sJitArg1.as(jtPointer));
            compiler->checkException();
            }
            break;


         case afReverse:
            compiler->callNative( (void *)runReverse, thisVal);
            break;

         case afCopy:
            compiler->callNative( (void *)runCopy, thisVal);
            compiler->convertReturnReg(etObject, inDest, destType );
            break;

         case afMap:
         case afFilter:
            {
            args[0]->genCode(compiler, sJitArg1.as(jtPointer), etObject);

            compiler->callNative( (void *)runProcess, thisVal, sJitArg1.as(jtPointer));
            compiler->checkException();
            compiler->convertReturnReg(etObject, inDest, destType );
            }
            break;



         case afIndexOf:
         case afLastIndexOf:
            {
            // The item, then fromIndex, which is null when the call leaves it out
            JitTemp item(compiler,etObject);
            args[0]->genCode(compiler, item, etObject);
            args[1]->genCode(compiler, sJitArg2, etObject);
            compiler->callNative( (void *)(FUNC==afIndexOf ? runIndexOf : runLastIndexOf), thisVal, item.as(jtPointer), sJitArg2.as(jtPointer));
            compiler->convertReturnReg(etInt, inDest, destType );
            }
            break;



         case afJoin:
            {
            JitTemp value(compiler,jtString);
            args[0]->genCode(compiler, value, etString);
            compiler->callNative( (void *)runJoin, thisVal, value);
            compiler->checkException();
            compiler->convert(value,etString, inDest, destType);
            }
            break;


         case afConcat:
            {
            args[0]->genCode(compiler, sJitArg1, etObject);
            compiler->callNative( (void *)arrayConcat, thisVal, sJitArg1.as(jtPointer));
            compiler->checkException();
            compiler->convertReturnReg(etObject, inDest, destType);
            }
            break;

         // The array is thisVal, evaluated and checked above: evaluating it
         //  again would run its side effects twice
         case af__SetSizeExact:
            args[0]->genCode(compiler, sJitArg1.as(jtInt), etInt);
            compiler->callNative( (void *)arraySetSizeExact, thisVal, sJitArg1.as(jtInt));
            compiler->checkException();
            break;

         case afResize:
            args[0]->genCode(compiler, sJitArg1.as(jtInt), etInt);
            compiler->callNative( (void *)arrayResize, thisVal, sJitArg1.as(jtInt));
            compiler->checkException();
            break;

         case afBlit:
            {

               // this, inDestElement, inSourceArray, inSourceElement, inElementCount
               JitMultiArgs fargs(compiler, 5);
               thisExpr->genCode(compiler, fargs.arg(0,jtPointer), etObject);
               genNullReferenceExceptionCheck(compiler, fargs.arg(0,jtPointer));
               args[0]->genCode(compiler, fargs.arg(1,jtInt), etInt);
               args[1]->genCode(compiler, fargs.arg(2,jtPointer), etObject);
               args[2]->genCode(compiler, fargs.arg(3,jtInt), etInt);
               args[3]->genCode(compiler, fargs.arg(4,jtInt), etInt);
               compiler->callNative( (void *)runBlit, fargs );
               compiler->checkException();
               break;
            }


         case af__set:
            {
               JitTemp index(compiler,etInt);
               args[0]->genCode(compiler, index, etInt);

               if (OP!=aoSet)
               {
                  args[1]->genCode(compiler, sJitArg2.as(jtPointer), etObject);
                  void *func = isKnownNumber(args[1]) ? (void *)runAssign<true> : (void *)runAssign<false>;
                  compiler->callNative( func, thisVal, index, sJitArg2.as(jtPointer));
                  compiler->checkException();
                  compiler->convertReturnReg(etObject, inDest, destType);
                  break;
               }

               switch(anyStoreType(args[1]))
               {
                  case etInt:
                     args[1]->genCode(compiler, sJitArg2.as(jtInt), etInt);
                     compiler->callNative( unsafe ? (void *)arraySetInt<true> : (void *)arraySetInt<false>, thisVal, index, sJitArg2.as(jtInt));
                     compiler->checkException();
                     compiler->convertReturnReg(etInt, inDest, destType);
                     break;
                  case etFloat:
                     {
                     JitTemp value(compiler, jtFloat);
                     args[1]->genCode(compiler, value, etFloat);
                     compiler->callNative( unsafe ? (void *)arraySetFloat<true> : (void *)arraySetFloat<false>, thisVal, index, value);
                     compiler->checkException();
                     compiler->convert(value,etFloat, inDest, destType);
                     }
                     break;
                  case etString:
                     {
                     JitTemp value(compiler, jtString);
                     args[1]->genCode(compiler, value, etString);
                     compiler->callNative( unsafe ? (void *)arraySetString<true> : (void *)arraySetString<false>, thisVal, index, value);
                     compiler->checkException();
                     compiler->convert(value,etString, inDest, destType);
                     }
                     break;
                  case etObject:
                     args[1]->genCode(compiler, sJitArg2.as(jtPointer), etObject);
                     compiler->callNative( unsafe ? (void *)arraySetObject<true> : (void *)arraySetObject<false>, thisVal, index, sJitArg2.as(jtPointer));
                     compiler->checkException();
                     compiler->convertReturnReg(etObject, inDest, destType);
                     break;
                  default: ; //?
               }
            }
            break;



         case afPush:
            {
               switch(anyStoreType(args[0]))
               {
                  case etInt:
                     args[0]->genCode(compiler, sJitArg1.as(jtInt), etInt);
                     compiler->callNative( (void *)arrayPushInt, thisVal, sJitArg1.as(jtInt));
                     compiler->checkException();
                     break;
                  case etFloat:
                     {
                     JitTemp value(compiler, jtFloat);
                     args[0]->genCode(compiler, value, etFloat);
                     compiler->callNative( (void *)arrayPushFloat, thisVal, value);
                     compiler->checkException();
                     }
                     break;
                  case etString:
                     {
                     JitTemp value(compiler, jtString);
                     args[0]->genCode(compiler, value, etString);
                     compiler->callNative( (void *)arrayPushString, thisVal, value);
                     compiler->checkException();
                     }
                     break;
                  case etObject:
                     args[0]->genCode(compiler, sJitArg1.as(jtPointer), etObject);
                     compiler->callNative( (void *)arrayPushObject, thisVal, sJitArg1.as(jtPointer));
                     compiler->checkException();
                     break;
                  default: ; //?
               }
               compiler->convertReturnReg(etInt, inDest, destType);
            }
            break;


         case afUnshift:
            {
               switch(anyStoreType(args[0]))
               {
                  case etInt:
                     args[0]->genCode(compiler, sJitArg1.as(jtInt), etInt);
                     compiler->callNative( (void *)arrayUnshiftInt, thisVal, sJitArg1.as(jtInt));
                     compiler->checkException();
                     break;
                  case etFloat:
                     {
                     JitTemp value(compiler, jtFloat);
                     args[0]->genCode(compiler, value, etFloat);
                     compiler->callNative( (void *)arrayUnshiftFloat, thisVal, value);
                     compiler->checkException();
                     }
                     break;
                  case etString:
                     {
                     JitTemp value(compiler, jtString);
                     args[0]->genCode(compiler, value, etString);
                     compiler->callNative( (void *)arrayUnshiftString, thisVal, value);
                     compiler->checkException();
                     }
                     break;
                  case etObject:
                     args[0]->genCode(compiler, sJitArg1.as(jtPointer), etObject);
                     compiler->callNative( (void *)arrayUnshiftObject, thisVal, sJitArg1.as(jtPointer));
                     compiler->checkException();
                     break;
                  default: ; //?
               }
            }
            break;




         case af__crement:
            {
               JitTemp index(compiler,etInt);
               args[0]->genCode(compiler, index, etInt);
               compiler->callNative( (void *)runCrement, thisVal, index);
               compiler->checkException();
               compiler->convertReturnReg(etObject, inDest, destType);
            }
            break;

         case afInsert:
            {
               JitTemp pos(compiler,jtPointer);
               args[0]->genCode(compiler, pos, etObject);
               args[1]->genCode(compiler, sJitArg2.as(jtPointer), etObject);
               compiler->callNative( (void *)runInsert, thisVal, pos, sJitArg2.as(jtPointer));
               compiler->checkException();
            }
            break;

         case afToString:
            {
               JitTemp result(compiler,jtString);
               compiler->callNative( (void *)runToString, thisVal, result);
               compiler->checkException();
               compiler->convert(result, etString, inDest, destType);
            }
            break;

         default:
            compiler->traceStrings("Unknown ArrayBuiltinAny:", getName() );
      }
   }
   #endif
};




template<int FUNC, int OP=(int)NoCrement::OP>
CppiaExpr *TCreateArrayAnyBuiltin(CppiaExpr *inSrc, CppiaExpr *thisExpr, Expressions &args, bool inUnsafe = false)
{
   if (gArrayArgCount[FUNC]!=args.size())
      throw "Bad arg count for array builtin";

   return new ArrayBuiltinAny<FUNC,OP>(inSrc, thisExpr, args, inUnsafe);
   return 0;
}



CppiaExpr *createArrayAnyBuiltin(CppiaExpr *src, CppiaExpr *inThisExpr, String field, Expressions &ioExpressions )
{
   if (field==HX_CSTRING("concat"))
      return TCreateArrayAnyBuiltin<afConcat>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("copy"))
      return TCreateArrayAnyBuiltin<afCopy>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("insert"))
      return TCreateArrayAnyBuiltin<afInsert>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("iterator"))
      return TCreateArrayAnyBuiltin<afIterator>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("keyValueIterator"))
      return TCreateArrayAnyBuiltin<afKeyValueIterator>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("join"))
      return TCreateArrayAnyBuiltin<afJoin>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("pop"))
      return TCreateArrayAnyBuiltin<afPop>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("push"))
      return TCreateArrayAnyBuiltin<afPush>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("contains"))
      return TCreateArrayAnyBuiltin<afContains>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("remove"))
      return TCreateArrayAnyBuiltin<afRemove>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("reverse"))
      return TCreateArrayAnyBuiltin<afReverse>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("shift"))
      return TCreateArrayAnyBuiltin<afShift>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("splice"))
      return TCreateArrayAnyBuiltin<afSplice>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("slice"))
      return TCreateArrayAnyBuiltin<afSlice>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("sort"))
      return TCreateArrayAnyBuiltin<afSort>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("toString"))
      return TCreateArrayAnyBuiltin<afToString>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("unshift"))
      return TCreateArrayAnyBuiltin<afUnshift>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("map"))
      return TCreateArrayAnyBuiltin<afMap>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("filter"))
      return TCreateArrayAnyBuiltin<afFilter>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("indexOf"))
      return TCreateArrayAnyBuiltin<afIndexOf>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("lastIndexOf"))
      return TCreateArrayAnyBuiltin<afLastIndexOf>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("__get") || field==HX_CSTRING("__unsafe_get"))
      return TCreateArrayAnyBuiltin<af__get>(src, inThisExpr, ioExpressions, field==HX_CSTRING("__unsafe_get"));
   if (field==HX_CSTRING("__set") || field==HX_CSTRING("__unsafe_set"))
      return TCreateArrayAnyBuiltin<af__set,aoSet>(src, inThisExpr, ioExpressions, field==HX_CSTRING("__unsafe_set"));
   if (field==HX_CSTRING("__SetSizeExact"))
      return TCreateArrayAnyBuiltin<af__SetSizeExact>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("blit"))
      return TCreateArrayAnyBuiltin<afBlit>(src, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("resize"))
      return TCreateArrayAnyBuiltin<afResize>(src, inThisExpr, ioExpressions);

   return 0;
}




} // end namespace hx
