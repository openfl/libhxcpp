#include <hxcpp.h>

#include "Cppia.h"

namespace hx
{

const char *gArrayFuncNames[] =
{
   "afConcat",
   "afCopy",
   "afInsert",
   "afIterator",
   "afKeyValueIterator",
   "afJoin",
   "afPop",
   "afPush",
   "afContains",
   "afRemove",
   "afReverse",
   "afShift",
   "afSlice",
   "afSplice",
   "afSort",
   "afToString",
   "afUnshift",
   "afMap",
   "afFilter",
   "afIndexOf",
   "afLastIndexOf",
   "af__get",
   "af__set",
   "af__crement",
   "af__SetSizeExact",
   "afBlit",
   "afResize",
};

int gArrayArgCount[] = 
{
   1, //afConcat,
   0, //afCopy,
   2, //afInsert,
   0, //afIterator,
   0, //afKeyValueIterator,
   1, //afJoin,
   0, //afPop,
   1, //afPush,
   1, //afContains,
   1, //afRemove,
   0, //afReverse,
   0, //afShift,
   2, //afSlice,
   2, //afSplice,
   1, //afSort,
   0, //afToString,
   1, //afUnshift,
   1, //afMap,
   1, //afFilter,
   2, //afIndexOf,
   2, //afLastIndexOf,
   1, //af__get,
   2, //af__set,
   1, //af__crement,
   1, //af__SetSizeExact,
   4, //afBlit,
   1, //afResize,
};


template<typename ELEM> static void *vtableOf() { return *(void **)Array_obj<ELEM>::__new(0,0).mPtr; }

void *getArrayVTable(ArrayType inType)
{
   // In the order of ArrayType
   static void * const vtables[] = {
      0,
      vtableOf<bool>(),
      vtableOf<int>(),
      vtableOf<Float>(),
      vtableOf<float>(),
      vtableOf<unsigned char>(),
      vtableOf<String>(),
      vtableOf<Dynamic>(),
      *(void **)cpp::VirtualArray_obj::__new(0,0).mPtr,
   };
   return vtables[inType];
}

void checkArrayType(hx::Object *inArray, ArrayType inType, bool inInt64s)
{
   // A host made of several modules can have a vtable of the same type in each
   bool same = false;
   switch(inType)
   {
      case arrBool: same = dynamic_cast<Array_obj<bool> *>(inArray); break;
      case arrUnsignedChar: same = dynamic_cast<Array_obj<unsigned char> *>(inArray); break;
      case arrInt: same = dynamic_cast<Array_obj<int> *>(inArray); break;
      case arrFloat: same = dynamic_cast<Array_obj<Float> *>(inArray); break;
      case arrFloat32: same = dynamic_cast<Array_obj<float> *>(inArray); break;
      case arrString: same = dynamic_cast<Array_obj<String> *>(inArray); break;
      case arrObject:
         same = dynamic_cast<Array_obj<Dynamic> *>(inArray) ||
                (inInt64s && dynamic_cast<Array_obj<cpp::Int64> *>(inArray));
         break;
      case arrAny: same = dynamic_cast<cpp::VirtualArray_obj *>(inArray); break;
      case arrNotArray: break;
   }
   if (!same)
      hx::BadCast();
}

// The array a blit to inDest copies from, converted as a cast to inType converts it: an
//  object that is no array becomes one of no elements, which has none to copy
static ArrayBase *blitSource(ArrayBase *inDest, hx::Object *inSource, ArrayType inType)
{
   if (inSource && *(void **)inSource!=*(void **)inDest)
      inSource = DynamicToArrayType(inSource, inType);
   return (ArrayBase *)inSource;
}

#ifdef CPPIA_JIT
static hx::Object * SLJIT_FUNC array_check_type(hx::Object *inArray, int inType, int inInt64s)
{
   TRY_NATIVE
   checkArrayType(inArray, (ArrayType)inType, inInt64s);
   return inArray;
   CATCH_NATIVE
   return 0;
}

static hx::Object * SLJIT_FUNC array_get_object(hx::Object *inArray, int inIndex)
{
   TRY_NATIVE
   checkArrayType(inArray, arrObject, true);
   return inArray->__GetItem(inIndex).mPtr;
   CATCH_NATIVE
   return 0;
}

void genArrayTypeCheck(CppiaCompiler *compiler, const JitVal &inArray, ArrayType inType, bool inInt64s)
{
   genNullReferenceExceptionCheck(compiler, inArray);
   JitReg array = isMemoryVal(inArray) ? sJitTemp0 : JitReg(inArray.reg0, jtPointer);
   if (isMemoryVal(inArray))
      compiler->move(array, inArray.as(jtPointer));
   JumpId same = compiler->compare(cmpP_EQUAL, array.star(jtPointer,0), JitVal(getArrayVTable(inType)));
   compiler->callNative( (void *)array_check_type, array.as(jtPointer), (int)inType, (int)inInt64s );
   compiler->checkException();
   // The call can use the register the array was in
   if (!isMemoryVal(inArray))
      compiler->move(array.as(jtPointer), sJitReturnReg.as(jtPointer));
   compiler->comeFrom(same);
}

// The same check for an element's read or write, in two parts, so that an array that
//  passes it jumps over nothing: a jump away on another vtable
static JumpId genOtherArray(CppiaCompiler *compiler, JitReg inArray, void *inVTable)
{
   return compiler->compare(cmpP_NOT_EQUAL, inArray.star(jtPointer,0), JitVal(inVTable));
}

// and what follows where that lands, which loses the registers
static void genCheckOtherArray(CppiaCompiler *compiler, const JitVal &inArray, ArrayType inType)
{
   compiler->callNative( (void *)array_check_type, inArray, (int)inType, (int)false );
   compiler->checkException();
}

void ArrayBuiltinBase::genArrayCheck(CppiaCompiler *compiler, const JitVal &inArray, bool inInt64s)
{
   genArrayTypeCheck(compiler, inArray, arrayType, inInt64s);
}
#endif

hx::Object *toArrayKind(hx::Object *inObject, ArrayType inType)
{
   if (!inObject || inType==arrNotArray || *(void **)inObject==getArrayVTable(inType) || inObject->__GetType()!=vtArray)
      return inObject;
   if (inType==arrAny)
      return cpp::VirtualArray(Dynamic(inObject)).mPtr;
   // A script has no type for a host's array of Int64s, and calls it one of objects
   if (inType==arrObject && dynamic_cast<Array_obj<cpp::Int64> *>(inObject))
      return inObject;
   return DynamicToArrayType(inObject, inType);
}


// ArrayBuiltinBase
ArrayBuiltinBase::ArrayBuiltinBase(CppiaExpr *inSrc, CppiaExpr *inThisExpr, Expressions &ioExpressions, ArrayType inType)
   : CppiaExpr(inSrc)
{
   thisExpr = inThisExpr;
   args.swap(ioExpressions);
   arrayType = inType;
   arrayVTable = getArrayVTable(inType);
}
const char *ArrayBuiltinBase::getName() { return "ArrayBuiltinBase"; }


CppiaExpr *ArrayBuiltinBase::link(CppiaModule &inData)
{
   thisExpr = toArrayOf(thisExpr->link(inData), arrayType);
   for(int a=0;a<args.size();a++)
      args[a] = args[a]->link(inData);
   return this;
}


#ifdef CPPIA_JIT
// The memory type of a 4-byte element. The JIT holds floats as doubles, so a
// Float32 element is converted on the way in and out.
template<typename ELEM>
inline JitType elem4JitType() { return ExprTypeOf<ELEM>::value==etFloat ? jtFloat32 : jtAny; }

static ArrayBase * SLJIT_FUNC array_expand_size(ArrayBase *inArray, int inSize)
{
   TRY_NATIVE
   inArray->Realloc(inSize+1);
   return inArray;
   CATCH_NATIVE
   return 0;
}

// blit, __SetSizeExact and resize throw for a range or size the array cannot
//  take, and the exception becomes the script's pending one, which the code
//  after the call checks. They are ArrayBase's whatever the element type, so
//  each is one function here: a copy for every element type and builtin, each
//  with its own exception handling, would take more sections than MSVC's
//  object file format allows.
static void SLJIT_FUNC array_set_size_exact(ArrayBase *inArray, int inSize)
{
   TRY_NATIVE
   inArray->__SetSizeExact(inSize);
   CATCH_NATIVE
}

static void SLJIT_FUNC array_resize(ArrayBase *inArray, int inSize)
{
   TRY_NATIVE
   inArray->resize(inSize);
   CATCH_NATIVE
}

static void SLJIT_FUNC array_blit(JitMultiArg *inArgs)
{
   // this, inDestElement, inSourceArray, inSourceElement, inElementCount, the ArrayType
   TRY_NATIVE
   ArrayBase *dest = (ArrayBase *)inArgs[0].obj;
   ArrayBase *source = blitSource(dest, inArgs[2].obj, (ArrayType)inArgs[5].ival);
   dest->Blit( inArgs[1].ival, source, inArgs[3].ival, inArgs[4].ival );
   CATCH_NATIVE
}

#endif
 



template<typename ELEM> struct ArrayTypeOf { enum { value = arrObject }; };
template<> struct ArrayTypeOf<bool> { enum { value = arrBool }; };
template<> struct ArrayTypeOf<unsigned char> { enum { value = arrUnsignedChar }; };
template<> struct ArrayTypeOf<int> { enum { value = arrInt }; };
template<> struct ArrayTypeOf<Float> { enum { value = arrFloat }; };
template<> struct ArrayTypeOf<float> { enum { value = arrFloat32 }; };
template<> struct ArrayTypeOf<String> { enum { value = arrString }; };

template<typename ELEM, typename FUNC>
struct ArraySetter : public ArrayBuiltinBase
{
   ArraySetter(CppiaExpr *inSrc, CppiaExpr *inThisExpr, Expressions &ioExpressions)
      : ArrayBuiltinBase(inSrc,inThisExpr,ioExpressions,(ArrayType)ArrayTypeOf<ELEM>::value)
   {
   }
   const char *getName() HXCPP_OVERRIDE { return "ArraySetter"; }
   ExprType getType() HXCPP_OVERRIDE
   {
      return (ExprType)ExprTypeOf<ELEM>::value;
   }
   bool isBoolInt() HXCPP_OVERRIDE { return ExprTypeIsBool<ELEM>::value; }
   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      Array_obj<ELEM> *thisVal = reinterpret_cast<Array_obj<ELEM>*>(thisExpr->runObject(ctx));
      BCR_CHECK;
      checkArray(thisVal);
      int i = args[0]->runInt(ctx);
      BCR_CHECK;
      // On a copy, and the element found after: the right-hand side can grow
      //  the array or move its items, which left a reference taken before
      //  pointing at the old buffer
      ELEM value = thisVal->__get(i);
      FUNC::run(value, ctx, args[1]);
      BCR_CHECK;
      ELEM &elem = thisVal->Item(i);
      elem = value;
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_CTX(thisVal,hx::PointerOf(elem),ctx);
      #endif
      return ValToInt(elem);
   }
   Float  runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      Array_obj<ELEM> *thisVal = reinterpret_cast<Array_obj<ELEM>*>(thisExpr->runObject(ctx));
      BCR_CHECK;
      checkArray(thisVal);
      int i = args[0]->runInt(ctx);
      BCR_CHECK;
      // On a copy, and the element found after: the right-hand side can grow
      //  the array or move its items, which left a reference taken before
      //  pointing at the old buffer
      ELEM value = thisVal->__get(i);
      FUNC::run(value, ctx, args[1]);
      BCR_CHECK;
      ELEM &elem = thisVal->Item(i);
      elem = value;
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_CTX(thisVal,hx::PointerOf(elem),ctx);
      #endif
      return ValToFloat(elem);
   }
   String  runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      Array_obj<ELEM> *thisVal = reinterpret_cast<Array_obj<ELEM>*>(thisExpr->runObject(ctx));
      BCR_CHECK;
      checkArray(thisVal);
      int i = args[0]->runInt(ctx);
      BCR_CHECK;
      // On a copy, and the element found after: the right-hand side can grow
      //  the array or move its items, which left a reference taken before
      //  pointing at the old buffer
      ELEM value = thisVal->__get(i);
      FUNC::run(value, ctx, args[1]);
      BCR_CHECK;
      ELEM &elem = thisVal->Item(i);
      elem = value;
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_CTX(thisVal,hx::PointerOf(elem),ctx);
      #endif
      return ValToString(elem);
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      Array_obj<ELEM> *thisVal = reinterpret_cast<Array_obj<ELEM>*>(thisExpr->runObject(ctx));
      BCR_CHECK;
      checkArray(thisVal);
      int i = args[0]->runInt(ctx);
      BCR_CHECK;
      // On a copy, and the element found after: the right-hand side can grow
      //  the array or move its items, which left a reference taken before
      //  pointing at the old buffer
      ELEM value = thisVal->__get(i);
      FUNC::run(value, ctx, args[1]);
      BCR_CHECK;
      ELEM &elem = thisVal->Item(i);
      elem = value;
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_CTX(thisVal,hx::PointerOf(elem),ctx);
      #endif
      return Dynamic(elem).mPtr;
   }

   #ifdef CPPIA_JIT

   static void * SLJIT_FUNC nativeRunInt(JitMultiArg *args)
   {
   TRY_NATIVE
      Array_obj<ELEM> *thisVal = reinterpret_cast<Array_obj<ELEM> *>(JitArg(args,0).obj);
      ELEM &elem = thisVal->Item( JitArg(args,1).ival );
      JitMultiArg arg2 = JitArg(args,2);
      FUNC::apply(elem, arg2.ival);
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_GET(thisVal,hx::PointerOf(elem));
      #endif
      return &elem;
   CATCH_NATIVE
   return 0;
}

   static void * SLJIT_FUNC nativeRunFloat(JitMultiArg *args)
   {
   TRY_NATIVE
      Array_obj<ELEM> *thisVal = reinterpret_cast<Array_obj<ELEM> *>(JitArg(args,0).obj);
      ELEM &elem = thisVal->Item( JitArg(args,1).ival );
      JitMultiArg arg2 = JitArg(args,2);
      FUNC::apply(elem, arg2.dval);
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_GET(thisVal,hx::PointerOf(elem));
      #endif
      return &elem;
   CATCH_NATIVE
   return 0;
}

   static void * SLJIT_FUNC nativeRunObject(JitMultiArg *args)
   {
   TRY_NATIVE
      Array_obj<ELEM> *thisVal = reinterpret_cast<Array_obj<ELEM> *>(JitArg(args,0).obj);
      ELEM &elem = thisVal->Item( JitArg(args,1).ival );
      Dynamic obj(JitArg(args,2).obj);
      FUNC::apply(elem, obj);
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_GET(thisVal,hx::PointerOf(elem));
      #endif
      return &elem;
   CATCH_NATIVE
   return 0;
}

   static void * SLJIT_FUNC nativeRunString(JitMultiArg *args)
   {
   TRY_NATIVE
      Array_obj<ELEM> *thisVal = reinterpret_cast<Array_obj<ELEM> *>(JitArg(args,0).obj);
      ELEM &elem = thisVal->Item( JitArg(args,1).ival );
      JitMultiArg arg2 = JitArg(args,2);
      FUNC::apply(elem, (* ((String *)(&arg2.sval) )) );
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_GET(thisVal,hx::PointerOf(elem));
      #endif
      return &elem;
   CATCH_NATIVE
   return 0;
}


   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
      ExprType rightHandType;
      switch((int)FUNC::op)
      {
         case aoMult:
         case aoSub:
            // Int elements stay in Int arithmetic, which wraps as compiled
            // code does: through a Float, a result past the Int range
            // converted to -2147483648
            rightHandType = elemType == etInt ? etInt : etFloat;
            break;

         case aoDiv:
         case aoMod:
            rightHandType = etFloat;
            break;

         case aoAnd:
         case aoOr:
         case aoXOr:
         case aoShl:
         case aoShr:
         case aoUShr:
            rightHandType = etInt;
            // Fell through to the element's type, so on an Array<Null<Int>>
            //  these did nothing under the JIT
            break;

         default:
            rightHandType = elemType;
      }

      if ((int)FUNC::op==aoSet)
      {
         JitTemp thisVal(compiler,jtPointer);
         thisExpr->genCode(compiler, thisVal, etObject);
         genNullReferenceExceptionCheck(compiler, thisVal);

         // sJitTemp1 = index
         JitTemp index(compiler,jtInt);
         args[0]->genCode(compiler, index, etInt);

         // Right-hand-size
         JitTemp value(compiler,getJitType(rightHandType));
         args[1]->genCode(compiler, value, rightHandType);

         compiler->move(sJitTemp1,index);

         // sJitTemp0 = this
         compiler->move(sJitTemp0, thisVal);

         JumpId otherArray = genOtherArray(compiler, sJitTemp0, arrayVTable);
         LabelId arrayOk = compiler->addLabel();

         // A negative index must not store - the unsigned length/alloc
         // compares below treat it as huge, the expand call is a no-op and
         // the store then lands before the buffer.  Compiled code drops the
         // write (Item() returns a dummy); match that, the expression
         // result is still the right-hand side.
         JumpId negativeIndex = compiler->compare( cmpI_SIG_LESS, sJitTemp1.as(jtInt), (int)0 );

         // Check length..
         JumpId lengthOk = compiler->compare( cmpI_LESS, sJitTemp1.as(jtInt),
                                            sJitTemp0.star(jtInt, ArrayBase::lengthOffset()) );


         // Signed: the allocated size of an array over storage that is not its
         // own is -1, which has no room and must not be taken for the most
         JumpId enough = compiler->compare( cmpI_SIG_LESS, sJitTemp1.as(jtInt),
                                            sJitTemp0.star(jtInt, ArrayBase::allocOffset()) );
         // Make some room
         compiler->callNative( (void *)array_expand_size,  sJitTemp0.as(jtPointer), sJitTemp1.as(jtInt) );
         compiler->checkException();
         // sJitTemp0 is still this, restore length...
         compiler->move( sJitTemp1,index);

         compiler->comeFrom(enough);

         // length = index + 1
         compiler->add(sJitTemp0.star(jtInt, ArrayBase::lengthOffset()), sJitTemp1.as(jtInt), (int)1);
         JumpId grown = compiler->jump();

         compiler->comeFrom(otherArray);
         genCheckOtherArray(compiler, thisVal, arrayType);
         compiler->move(sJitTemp1, index);
         compiler->move(sJitTemp0, thisVal);
         compiler->jump(arrayOk);

         compiler->comeFrom(grown);
         compiler->comeFrom(lengthOk);

         // sJitTemp0 = this,
         // sJitTemp1 = index,
         // value = right hand side


         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
            compiler->move(sJitTemp2,sJitTemp0.as(jtPointer));
         #endif
         // sJitTemp0 = this->base
         compiler->move(sJitTemp0, sJitTemp0.star(jtPointer, ArrayBase::baseOffset()).as(jtPointer) );

         if (sizeof(ELEM)==1) // uchar, bool
         {
            compiler->move( sJitTemp0.atReg(sJitTemp1).as(jtByte), value );
         }
         else if (elemType==etString)
         {
            compiler->mult( sJitTemp1, sJitTemp1.as(jtInt), (int)sizeof(String), false );
            compiler->add( sJitTemp0, sJitTemp0.as(jtPointer), sJitTemp1);
            compiler->move( sJitTemp0.star(jtInt), value.as(jtInt) );
            compiler->move( sJitTemp0.star(jtPointer,StringOffset::Ptr), value.as(jtPointer) + StringOffset::Ptr );
            #ifdef HXCPP_GC_GENERATIONAL
            genWriteBarrier(compiler, sJitTemp2, value.as(jtPointer) + StringOffset::Ptr );
            #endif
         }
         else if (sizeof(ELEM)==2)
         {
            compiler->move( sJitTemp0.atReg(sJitTemp1,1), value );
         }
         else if (sizeof(ELEM)==4)
         {
            compiler->move( sJitTemp0.atReg(sJitTemp1,2,elem4JitType<ELEM>()), value );
            #ifdef HXCPP_GC_GENERATIONAL
            if (hx::ContainsPointers<ELEM>())
               genWriteBarrier(compiler, sJitTemp2, value );
            #endif
         }
         else if (sizeof(ELEM)==8)
         {
            compiler->move( sJitTemp0.atReg(sJitTemp1,3), value );
            #ifdef HXCPP_GC_GENERATIONAL
            if (hx::ContainsPointers<ELEM>())
               genWriteBarrier(compiler, sJitTemp2, value );
            #endif
         }
         else
         {
            printf("Unknown element size\n");
         }

         compiler->comeFrom(negativeIndex);

         if (destType!=etVoid && destType!=etNull)
         {
            compiler->convert( value, rightHandType, inDest, destType, isBoolInt() );
         }
      }
      else
      {
         // this, inDestElement, index, value(right hand side)
         JitMultiArgs margs(compiler, 3);
         thisExpr->genCode(compiler, margs.arg(0,jtPointer), etObject);
         genArrayCheck(compiler, margs.arg(0,jtPointer));
         args[0]->genCode(compiler, margs.arg(1,jtInt), etInt);
         args[1]->genCode(compiler, margs.arg(2,getJitType(rightHandType)), rightHandType);

         switch(rightHandType)
         {
            case etInt:
               compiler->callNative( (void *)nativeRunInt, margs );
               compiler->checkException();
               break;
            case etFloat:
               compiler->callNative( (void *)nativeRunFloat, margs );
               compiler->checkException();
               break;
            case etString:
               compiler->callNative( (void *)nativeRunString, margs );
               compiler->checkException();
               break;
            case etObject:
               compiler->callNative( (void *)nativeRunObject, margs );
               compiler->checkException();
               break;
            default:
               throw "Bad array set type";
         }

         if (destType!=etVoid && destType!=etNull)
         {
            JitType ptrType = getJitType(elemType);

            if (sizeof(ELEM)==1)
                ptrType = jtByte;
            else if (sizeof(ELEM)==2)
                ptrType = jtShort;
            if (sizeof(ELEM)==4 && elemType==etFloat)
            {
               compiler->move( sJitTempF0, sJitReturnReg.star(jtFloat32) );
               compiler->convert( sJitTempF0, elemType, inDest, destType );
            }
            else
               compiler->convert( sJitReturnReg.star(ptrType), elemType, inDest, destType );
         }
      }
   }
   #endif
};

#ifdef CPPIA_JIT
static hx::Object *SLJIT_FUNC objGetIndex(hx::Object *inArray, int inIndex)
{
   return Dynamic(inArray->__GetItem(inIndex)).mPtr;
}
#endif


// How the jit passes an element to a native helper, and get, which gives the
//  helper its value. A Float or a String goes by address, of a jit temporary
//  that can be unaligned, so get copies it out (see JitLoad)
template<typename T>
struct ExprBaseTypeOf { typedef hx::Object *Base; static hx::Object *get(Base inBase) { return inBase; } };
struct ExprBaseInt { typedef int Base; static int get(Base inBase) { return inBase; } };
struct ExprBaseDouble { typedef const double *Base; static double get(Base inBase) { return JitLoad(inBase); } };
template<> struct ExprBaseTypeOf<int> : public ExprBaseInt { };
template<> struct ExprBaseTypeOf<unsigned char> : public ExprBaseInt { };
template<> struct ExprBaseTypeOf<bool> : public ExprBaseInt { };
template<> struct ExprBaseTypeOf<Float> : public ExprBaseDouble { };
template<> struct ExprBaseTypeOf<float> : public ExprBaseDouble { };
template<> struct ExprBaseTypeOf<String> { typedef const String *Base; static String get(Base inBase) { return JitLoad(inBase); } };



template<typename ELEM, int FUNC, typename CREMENT>
struct ArrayBuiltin : public ArrayBuiltinBase
{
   bool unsafe;

   ArrayBuiltin(CppiaExpr *inSrc, CppiaExpr *inThisExpr, Expressions &ioExpressions, bool inUnsafe)
      : ArrayBuiltinBase(inSrc,inThisExpr,ioExpressions,(ArrayType)ArrayTypeOf<ELEM>::value)
   {
      unsafe = inUnsafe;
   }
   CppiaExpr *link(CppiaModule &inModule) HXCPP_OVERRIDE
   {
      ArrayBuiltinBase::link(inModule);
      if (FUNC==afConcat)
         args[0] = toArrayOf(args[0], arrayType);
      else if (FUNC==afBlit)
         args[1] = toArrayOf(args[1], arrayType);
      return this;
   }
   ArrayType getArrayType() HXCPP_OVERRIDE
   {
      return FUNC==afConcat || FUNC==afCopy || FUNC==afSlice || FUNC==afSplice || FUNC==afFilter ?
         arrayType : arrNotArray;
   }
   const char *getName() HXCPP_OVERRIDE { return gArrayFuncNames[FUNC]; }

   // Where a value is stored. A script may give an unsafe set any position, as
   //  Vector does not check one, so outside the array it is dropped, as a
   //  negative one is, and the array does not grow
   ELEM &itemToSet(Array_obj<ELEM> *inArray, int inIndex)
   {
      if (unsafe && inIndex>=inArray->length)
         inIndex = -1;
      return inArray->Item(inIndex);
   }

   // Bools travel as Int, so what boxes the result must be told it is one
   bool isBoolInt() HXCPP_OVERRIDE
   {
      return FUNC==afContains || FUNC==afRemove ||
             ((FUNC==af__get || FUNC==af__set) && ExprTypeIsBool<ELEM>::value);
   }

   ExprType getType() HXCPP_OVERRIDE
   {
      switch(FUNC)
      {
         case af__get:
         case af__set:
         case af__crement:
            return (ExprType)ExprTypeOf<ELEM>::value;

         case afPop:
         //case afUnshift:
            if (ExprTypeOf<ELEM>::value==(int)etString)
               return etString;
            return etObject;

         case afJoin:
         case afToString:
            return etString;

         case afSort:
         case afInsert:
         case afUnshift:
         case af__SetSizeExact:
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


   int runInt(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (FUNC==afPush)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         ELEM elem;
         runValue(elem,ctx,args[0]);
         BCR_CHECK;
         int result =  thisVal->push(elem);
         return result;
      }
      if (FUNC==afPop)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return ValToInt(thisVal->pop());
      }
      if (FUNC==afShift)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return ValToInt(thisVal->shift());
      }
      if (FUNC==afContains)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         ELEM elem;
         runValue(elem,ctx,args[0]);
         BCR_CHECK;
         return thisVal->contains(elem);
      }
      if (FUNC==afRemove)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         ELEM elem;
         runValue(elem,ctx,args[0]);
         BCR_CHECK;
         return thisVal->remove(elem);
      }
      if (FUNC==afIndexOf)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         ELEM elem;
         runValue(elem,ctx,args[0]);
         BCR_CHECK;
         hx::Object *start = args[1]->runObject(ctx);
         BCR_CHECK;
         return thisVal->indexOf(elem,start);
      }
      if (FUNC==afLastIndexOf)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         ELEM elem;
         runValue(elem,ctx,args[0]);
         BCR_CHECK;
         hx::Object *start = args[1]->runObject(ctx);
         BCR_CHECK;
         return thisVal->lastIndexOf(elem, start);
      }
      if (FUNC==af__get && (ExprType)ExprTypeOf<ELEM>::value==etObject)
         return ValToInt(Dynamic(runObject(ctx)));
      if (FUNC==af__get)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int idx = args[0]->runInt(ctx);
         BCR_CHECK;
         return ValToInt(thisVal->__get(idx));
      }
      if (FUNC==af__set)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int i = args[0]->runInt(ctx);
         BCR_CHECK;
         ELEM elem;
         runValue(elem,ctx,args[1]);
         BCR_CHECK;
         itemToSet(thisVal,i) = elem;
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
            HX_OBJ_WB_GET(thisVal, hx::PointerOf(elem));
         #endif
         return ValToInt(elem);
      }
      if (FUNC==af__crement)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int idx = args[0]->runInt(ctx);
         BCR_CHECK;
         ELEM &elem = thisVal->Item(idx);
         int result = ValToInt(CREMENT::run(elem));
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
           HX_OBJ_WB_CTX(thisVal,hx::PointerOf(elem),ctx);
         #endif
         return result;
      }


      return 0;
   }
   Float       runFloat(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (FUNC==afPop)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return ValToFloat(thisVal->pop());
      }
      if (FUNC==afShift)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return ValToFloat(thisVal->shift());
      }
      if (FUNC==af__get && (ExprType)ExprTypeOf<ELEM>::value==etObject)
         return ValToFloat(Dynamic(runObject(ctx)));
      if (FUNC==af__get)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return ValToFloat(thisVal->__get(args[0]->runInt(ctx)));
      }
      if (FUNC==af__set)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int i = args[0]->runInt(ctx);
         ELEM elem;
         runValue(elem,ctx,args[1]);
         BCR_CHECK;
         itemToSet(thisVal,i) = elem;
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
            HX_OBJ_WB_GET(thisVal, hx::PointerOf(elem));
         #endif
         return ValToFloat(elem);
      }
      if (FUNC==af__crement)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         checkArray(thisVal);
         ELEM &elem = thisVal->Item(args[0]->runInt(ctx));

         Float result = ValToFloat(CREMENT::run(elem));
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
           HX_OBJ_WB_CTX(thisVal,hx::PointerOf(elem),ctx);
         #endif
         return result;
      }

      // indexOf and lastIndexOf used as a Float returned 0 without running
      if (FUNC==afPush || FUNC==afIndexOf || FUNC==afLastIndexOf)
         return runInt(ctx);
      return 0.0;
   }


   ::String    runString(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (FUNC==afPop)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return ValToString(thisVal->pop());
      }
      if (FUNC==afShift)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return ValToString(thisVal->shift());
      }
      if (FUNC==af__get && (ExprType)ExprTypeOf<ELEM>::value==etObject)
         return ValToString(Dynamic(runObject(ctx)));
      if (FUNC==af__get)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int idx = args[0]->runInt(ctx);
         BCR_CHECK;
         return ValToString(thisVal->__get(idx));
      }
      if (FUNC==af__set)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int i = args[0]->runInt(ctx);
         BCR_CHECK;
         ELEM elem;
         runValue(elem,ctx,args[1]);
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
            HX_OBJ_WB_GET(thisVal, hx::PointerOf(elem));
         #endif
         BCR_CHECK;
         return ValToString( itemToSet(thisVal,i) = elem);
      }
      if (FUNC==af__crement)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int idx = args[0]->runInt(ctx);
         BCR_CHECK;
         ELEM &elem = thisVal->Item(idx);
         String result = ValToString(CREMENT::run(elem));
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
           HX_OBJ_WB_CTX(thisVal,hx::PointerOf(elem),ctx);
         #endif
         return result;
      }


      if (FUNC==afJoin)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal, true);
         String space = args[0]->runString(ctx);
         BCR_CHECK;
         return thisVal->join(space);
      }

      if (FUNC==afToString)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal, true);
         return thisVal->toString();
      }

      if (FUNC==afContains || FUNC==afRemove)
         return Dynamic(runInt(ctx)!=0)->toString();
      if (FUNC==afPush || FUNC==afIndexOf || FUNC==afLastIndexOf)
         return Dynamic(runInt(ctx))->toString();

      return runObject(ctx)->toString();
   }
   hx::Object *runObject(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (FUNC==af__get)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal, true);
         int idx = args[0]->runInt(ctx);
         BCR_CHECK;
         return thisVal->__GetItem(idx).mPtr;
      }
      if (FUNC==af__set)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int i = args[0]->runInt(ctx);
         BCR_CHECK;
         ELEM elem;
         runValue(elem,ctx,args[1]);
         BCR_CHECK;
         itemToSet(thisVal,i) = elem;
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
            HX_OBJ_WB_GET(thisVal, hx::PointerOf(elem));
         #endif
         return Dynamic(elem).mPtr;
      }
      if (FUNC==af__crement)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int idx = args[0]->runInt(ctx);
         BCR_CHECK;
         ELEM &elem = thisVal->Item(idx);
         Dynamic result(CREMENT::run(elem));
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
           HX_OBJ_WB_CTX(thisVal,hx::PointerOf(elem),ctx);
         #endif
         return result.mPtr;

      }

      if (FUNC==afPop)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return Dynamic(thisVal->pop()).mPtr;
      }
      if (FUNC==afShift)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return Dynamic(thisVal->shift()).mPtr;
      }


      if (FUNC==afConcat)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         Array_obj<ELEM> *inVal = (Array_obj<ELEM>*)args[0]->runObject(ctx);
         BCR_CHECK;
         if (inVal)
            checkArray(inVal);
         return thisVal->concat(inVal).mPtr;
      }
      if (FUNC==afCopy)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return thisVal->copy().mPtr;
      }
      if (FUNC==afSplice)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int pos = args[0]->runInt(ctx);
         BCR_CHECK;
         int end = args[1]->runInt(ctx);
         BCR_CHECK;
         return thisVal->splice(pos,end).mPtr;
      }
      if (FUNC==afSlice)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         int pos = args[0]->runInt(ctx);
         BCR_CHECK;
         hx::Object *end = args[1]->runObject(ctx);
         BCR_CHECK;
         return thisVal->slice(pos,end).mPtr;
      }
      if (FUNC==afMap)
      {
         // TODO - maybe make this more efficient
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         Dynamic func = args[0]->runObject(ctx);
         BCR_CHECK;
#if (HXCPP_API_LEVEL>=500)
         Dynamic result = thisVal->template map<::Dynamic>(func);
#else
         Dynamic result = thisVal->map(func);
#endif
         return result.mPtr;
      }
      if (FUNC==afFilter)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         Dynamic func = args[0]->runObject(ctx);
         BCR_CHECK;
         return thisVal->filter(func).mPtr;
      }

      if (FUNC==afIterator)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return thisVal->iterator().mPtr;
      }
      if (FUNC==afKeyValueIterator)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_CHECK;
         checkArray(thisVal);
         return thisVal->keyValueIterator().mPtr;
      }

      if (FUNC==afContains || FUNC==afRemove)
         return Dynamic(runInt(ctx)!=0).mPtr;
      if (FUNC==afPush || FUNC==afIndexOf || FUNC==afLastIndexOf)
         return Dynamic(runInt(ctx)).mPtr;

      if (FUNC==afJoin || FUNC==afToString)
         return Dynamic(runString(ctx)).mPtr;


      return 0;
   }
   void        runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      if (FUNC==afPop)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal);
         thisVal->pop();
      }
      if (FUNC==afShift)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal);
         thisVal->shift();
      }
      if (FUNC==af__set)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal);
         int i = args[0]->runInt(ctx);
         BCR_VCHECK;
         ELEM elem;
         runValue(elem,ctx,args[1]);
         BCR_VCHECK;
         itemToSet(thisVal,i) = elem;
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
            HX_OBJ_WB_CTX(thisVal, hx::PointerOf(elem), ctx);
         #endif

      }
      if (FUNC==af__crement)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal);
         int idx = args[0]->runInt(ctx);
         BCR_VCHECK;
         ELEM &elem = thisVal->Item(idx);
         CREMENT::run(elem);
         #ifdef HXCPP_GC_GENERATIONAL
         if (hx::ContainsPointers<ELEM>())
           HX_OBJ_WB_CTX(thisVal,hx::PointerOf(elem),ctx);
         #endif
      }

      if (FUNC==afPush || FUNC==afContains || FUNC==afRemove || FUNC==afIndexOf || FUNC==afLastIndexOf)
         runInt(ctx);

      if (FUNC==afConcat || FUNC==afCopy || FUNC==afReverse || FUNC==afSplice || FUNC==afSlice ||
           FUNC==afMap || FUNC==afFilter || FUNC==afIterator || FUNC==afKeyValueIterator)
         runObject(ctx);

      // Statements too: they run the receiver and each element's toString,
      //  which were skipped, as the JIT and the other targets do not
      if (FUNC==afJoin || FUNC==afToString)
         runString(ctx);

      if (FUNC==afReverse)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal, true);
         thisVal->__reverse();
      }
      if (FUNC==afSort)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal);
         Dynamic func = args[0]->runObject(ctx);
         BCR_VCHECK;
         thisVal->sort(func);
      }
      if (FUNC==afInsert)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal);
         int pos = args[0]->runInt(ctx);
         BCR_VCHECK;
         ELEM elem;
         runValue(elem,ctx,args[1]);
         BCR_VCHECK;
         thisVal->insert(pos,elem);
      }
      if (FUNC==afUnshift)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal);
         ELEM elem;
         runValue(elem,ctx,args[0]);
         BCR_VCHECK;
         thisVal->unshift(elem);
      }
      if (FUNC==af__SetSizeExact)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal, true);
         int size = args[0]->runInt(ctx);
         BCR_VCHECK;
         thisVal->__SetSizeExact(size);
      }

      if (FUNC==afResize)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM>*)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal, true);
         int size = args[0]->runInt(ctx);
         BCR_VCHECK;
         thisVal->resize(size);
      }


      if (FUNC==afBlit)
      {
         Array_obj<ELEM> *thisVal = (Array_obj<ELEM> *)thisExpr->runObject(ctx);
         BCR_VCHECK;
         checkArray(thisVal);
         int destElem = args[0]->runInt(ctx);
         BCR_VCHECK;
         hx::Object *srcArray = args[1]->runObject(ctx);
         BCR_VCHECK;
         int srcElem = args[2]->runInt(ctx);
         BCR_VCHECK;
         int elemCount = args[3]->runInt(ctx);
         BCR_VCHECK;
         thisVal->Blit(destElem, blitSource(thisVal, srcArray, arrayType), srcElem, elemCount);
         return;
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
               replace = new ArraySetter<ELEM,AssignSet>(this,thisExpr,args);
               break;
            case aoAdd:
               replace = new ArraySetter<ELEM,AssignAdd>(this,thisExpr,args);
               break;
            case aoMult:
               replace = new ArraySetter<ELEM,AssignMult>(this,thisExpr,args);
               break;
            case aoDiv:
               replace = new ArraySetter<ELEM,AssignDiv>(this,thisExpr,args);
               break;
            case aoSub:
               replace = new ArraySetter<ELEM,AssignSub>(this,thisExpr,args);
               break;
            case aoAnd:
               replace = new ArraySetter<ELEM,AssignAnd>(this,thisExpr,args);
               break;
            case aoOr:
               replace = new ArraySetter<ELEM,AssignOr>(this,thisExpr,args);
               break;
            case aoXOr:
               replace = new ArraySetter<ELEM,AssignXOr>(this,thisExpr,args);
               break;
            case aoShl:
               replace = new ArraySetter<ELEM,AssignShl>(this,thisExpr,args);
               break;
            case aoShr:
               replace = new ArraySetter<ELEM,AssignShr>(this,thisExpr,args);
               break;
            case aoUShr:
               replace = new ArraySetter<ELEM,AssignUShr>(this,thisExpr,args);
               break;
            case aoMod:
               replace = new ArraySetter<ELEM,AssignMod>(this,thisExpr,args);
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
               replace = new ArrayBuiltin<ELEM,af__crement,CrementPreInc>(this,thisExpr,args,false);
               break;
            case coPostInc :
               replace = new ArrayBuiltin<ELEM,af__crement,CrementPostInc>(this,thisExpr,args,false);
               break;
            case coPreDec :
               replace = new ArrayBuiltin<ELEM,af__crement,CrementPreDec>(this,thisExpr,args,false);
               break;
            case coPostDec :
               replace = new ArrayBuiltin<ELEM,af__crement,CrementPostDec>(this,thisExpr,args,false);
               break;
            default:
               return 0;
         }
         return replace;
      }
      return 0;
   }

   #ifdef CPPIA_JIT
   static ArrayBase * SLJIT_FUNC array_expand(ArrayBase *inArray)
   {
      TRY_NATIVE
      inArray->Realloc( inArray->length + 1 );
      return inArray;
      CATCH_NATIVE
      return 0;
   }
   static void SLJIT_FUNC runSort( Array_obj<ELEM> *inArray, hx::Object *inFunc)
   {
      TRY_NATIVE
      inArray->sort( Dynamic(inFunc) );
      CATCH_NATIVE
   }
   static void SLJIT_FUNC runJoin( Array_obj<ELEM> *inArray, String *ioValue)
   {
      TRY_NATIVE
      JitStore(ioValue, inArray->join( JitLoad(ioValue) ));
      CATCH_NATIVE
   }

   static void SLJIT_FUNC runElem( Array_obj<ELEM> *inArray, int inIndex)
   {
   TRY_NATIVE
      ELEM &t = Array<ELEM>(inArray)[inIndex];
      CREMENT::run(t);
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_GET(inArray,hx::PointerOf(t));
      #endif
   CATCH_NATIVE
}

   static int SLJIT_FUNC runIntCrement( Array_obj<ELEM> *inArray, int inIndex)
   {
   TRY_NATIVE
      ELEM &t = Array<ELEM>(inArray)[inIndex];
      int result =  ValToInt( CREMENT::run(t) );
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_GET(inArray,hx::PointerOf(t));
      #endif
      return result;
   CATCH_NATIVE
   return 0;
}

   static void SLJIT_FUNC runFloatCrement( Array_obj<ELEM> *inArray, int inIndex, double *d)
   {
   TRY_NATIVE
      ELEM &t = Array<ELEM>(inArray)[inIndex];
      JitStore(d, ValToFloat( CREMENT::run(t) ));
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_GET(inArray,hx::PointerOf(t));
      #endif
   CATCH_NATIVE
}

   static hx::Object * SLJIT_FUNC runObjCrement( Array_obj<ELEM> *inArray, int inIndex)
   {
   TRY_NATIVE
      ELEM &t = Array<ELEM>(inArray)[inIndex];
      Dynamic result( CREMENT::run(t) );
      #ifdef HXCPP_GC_GENERATIONAL
      if (hx::ContainsPointers<ELEM>())
         HX_OBJ_WB_GET(inArray,hx::PointerOf(t));
      #endif
      return result.mPtr;
   CATCH_NATIVE
   return 0;
}

   static int SLJIT_FUNC runContains( Array_obj<ELEM> *inArray, typename ExprBaseTypeOf<ELEM>::Base inBase)
   {
      return inArray->contains(ExprBaseTypeOf<ELEM>::get(inBase));
   }

   static int SLJIT_FUNC runRemove( Array_obj<ELEM> *inArray, typename ExprBaseTypeOf<ELEM>::Base inBase)
   {
      return inArray->remove(ExprBaseTypeOf<ELEM>::get(inBase));
   }


   static void SLJIT_FUNC runUnshift( Array_obj<ELEM> *inArray, typename ExprBaseTypeOf<ELEM>::Base inBase)
   {
      inArray->unshift(ExprBaseTypeOf<ELEM>::get(inBase));
   }


   static int SLJIT_FUNC runIndex( Array_obj<ELEM> *inArray, typename ExprBaseTypeOf<ELEM>::Base inBase, hx::Object *pos)
   {
      if (FUNC==afIndexOf)
         return inArray->indexOf(ExprBaseTypeOf<ELEM>::get(inBase),pos);
      else
         return inArray->lastIndexOf(ExprBaseTypeOf<ELEM>::get(inBase),pos);
   }

   static void SLJIT_FUNC runInsert( Array_obj<ELEM> *inArray, int pos, typename ExprBaseTypeOf<ELEM>::Base inBase)
   {
      inArray->insert(pos, ExprBaseTypeOf<ELEM>::get(inBase));
   }

   // TODO - string
   static hx::Object * SLJIT_FUNC runShift( Array_obj<ELEM> *inArray )
   {
      return Dynamic(inArray->shift()).mPtr;
   }

   static hx::Object * SLJIT_FUNC runSlice( Array_obj<ELEM> *inArray, int pos, hx::Object *end )
   {
      return inArray->slice(pos, end).mPtr;
   }

   static hx::Object * SLJIT_FUNC runSplice( Array_obj<ELEM> *inArray, int pos, int len )
   {
      return inArray->splice(pos, len).mPtr;
   }

   static void SLJIT_FUNC runRemoveRange( Array_obj<ELEM> *inArray, int pos, int len )
   {
      inArray->removeRange(pos, len);
   }

   static void SLJIT_FUNC runReverse( Array_obj<ELEM> *inArray )
   {
      // The array's own, as Int64s take twice the room of objects on 32-bit
      inArray->__reverse();
   }

   static hx::Object *SLJIT_FUNC runConcat( Array_obj<ELEM> *inArray, Array_obj<ELEM> *inOther )
   {
      // A null array to append throws: the exception becomes the script's
      //  pending one, which the code after the call checks
      TRY_NATIVE
      if (inOther)
         checkArrayType(inOther, (ArrayType)ArrayTypeOf<ELEM>::value);
      return inArray->concat(inOther).mPtr;
      CATCH_NATIVE
      return 0;
   }


   static hx::Object *SLJIT_FUNC runGetIteratator( Array_obj<ELEM> *inArray )
   {
      return inArray->iterator().mPtr;
   }

   static hx::Object *SLJIT_FUNC runGetKeyValueIteratator( Array_obj<ELEM> *inArray )
   {
      return inArray->keyValueIterator().mPtr;
   }


   static void SLJIT_FUNC runToString( Array_obj<ELEM> *inArray, String *outString )
   {
      TRY_NATIVE
      JitStore(outString, inArray->toString());
      CATCH_NATIVE
   }

   static hx::Object * SLJIT_FUNC runCopy( Array_obj<ELEM> *inArray)
   {
      return inArray->copy().mPtr;
   }


   static hx::Object * SLJIT_FUNC runProcess( Array_obj<ELEM> *inArray, hx::Object *inFunction)
   {
      TRY_NATIVE
      if (FUNC==afMap)
      {
#if (HXCPP_API_LEVEL>=500)
         Dynamic result = inArray->template map<::Dynamic>(Dynamic(inFunction));
#else
         Dynamic result = inArray->map(Dynamic(inFunction));
#endif
         return result.mPtr;
      }
      else
      {
         Array<ELEM> result = inArray->filter(Dynamic(inFunction));
         return result.mPtr;
      }
      CATCH_NATIVE
      return 0;
   }


   static bool isBoolElem() { return ExprTypeIsBool<ELEM>::value; }

   void genCode(CppiaCompiler *compiler, const JitVal &inDest, ExprType destType) HXCPP_OVERRIDE
   {
      // TODO - null check
      switch(FUNC)
      {
         // Array<ELEM>
         case afPush:
            {
               thisExpr->genCode(compiler, sJitTemp0, etObject);
               genArrayCheck(compiler, sJitTemp0);

               JitTemp arrayThis(compiler,jtPointer);
               compiler->move(arrayThis, sJitTemp0);

               // The value first: an argument that grows the array would otherwise
               //  leave the room made for it too small
               ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
               JitTemp tempVal(compiler,getJitType(elemType));
               args[0]->genCode(compiler, tempVal, elemType);

               compiler->move(sJitTemp0, arrayThis);
               // Signed, see the aoSet path - the allocated size can be -1
               JumpId enough = compiler->compare( cmpI_SIG_LESS, sJitTemp0.star(jtInt, ArrayBase::lengthOffset()),
                                                             sJitTemp0.star(jtInt, ArrayBase::allocOffset()) );

               compiler->callNative( (void *)array_expand,  sJitTemp0 );
               compiler->checkException();
               compiler->comeFrom(enough);

               // sJitTemp1 = this
               compiler->move(sJitTemp1, arrayThis);
               // sJitTemp0 = length
               compiler->move(sJitTemp0, sJitTemp1.star(jtInt, ArrayBase::lengthOffset()) );
               // this->length = length+1
               compiler->add(sJitTemp1.star(jtInt, ArrayBase::lengthOffset()), sJitTemp0, (int)1 );

               JitTemp length(compiler, jtInt);
               if (destType!=etVoid)
                  compiler->add(length, sJitTemp0, (int)1 );

               #ifdef HXCPP_GC_GENERATIONAL
               if (hx::ContainsPointers<ELEM>())
                  compiler->move(sJitTemp2, sJitTemp1.as(jtPointer));
               #endif

               // sJitTemp1 = this->base
               compiler->move(sJitTemp1, sJitTemp1.star(jtPointer, ArrayBase::baseOffset()).as(jtPointer) );

               if (sizeof(ELEM)==1) // uchar, bool
               {
                  compiler->move( sJitTemp1.atReg(sJitTemp0).as(jtByte), tempVal );
               }
               else if (elemType==etString)
               {
                  compiler->mult( sJitTemp0, sJitTemp0.as(jtInt), (int)sizeof(String), false );
                  compiler->add( sJitTemp0, sJitTemp1.as(jtPointer), sJitTemp0);

                  compiler->move( sJitTemp0.star(jtInt), tempVal.as(jtInt) );
                  compiler->move( sJitTemp0.star(jtPointer,StringOffset::Ptr), tempVal.as(jtPointer) + StringOffset::Ptr );
                  #ifdef HXCPP_GC_GENERATIONAL
                  genWriteBarrier(compiler, sJitTemp2, tempVal.as(jtPointer) + StringOffset::Ptr );
                  #endif
               }
               else if (sizeof(ELEM)==2)
               {
                  compiler->move( sJitTemp1.atReg(sJitTemp0,1), tempVal );
               }
               else if (sizeof(ELEM)==4)
               {
                  compiler->move( sJitTemp1.atReg(sJitTemp0,2,elem4JitType<ELEM>()), tempVal );
                  #ifdef HXCPP_GC_GENERATIONAL
                  if (hx::ContainsPointers<ELEM>())
                     genWriteBarrier(compiler, sJitTemp2, tempVal );
                  #endif
               }
               else if (sizeof(ELEM)==8)
               {
                  compiler->move( sJitTemp1.atReg(sJitTemp0,3), tempVal );
                  #ifdef HXCPP_GC_GENERATIONAL
                  if (hx::ContainsPointers<ELEM>())
                     genWriteBarrier(compiler, sJitTemp2, tempVal );
                  #endif
               }
               else
               {
                  printf("Unknown element size\n");
               }

               if (destType!=etNull)
                  compiler->convert(length, etInt, inDest, destType );

               break;
            }

         // Array<ELEM>
         case af__set:
            {
               JitTemp thisVal(compiler, jtPointer);
               JitTemp index(compiler, jtInt);
               ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
               JitTemp tempVal(compiler, elemType);

               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal);
               args[0]->genCode(compiler, index, etInt);
               args[1]->genCode(compiler, tempVal, elemType);

               compiler->move(sJitTemp0.as(jtPointer), thisVal);
               compiler->move(sJitTemp1.as(jtInt), index);
               JumpId outside = 0;
               if (unsafe)
               {
                  // Dropped outside the array, see itemToSet.  Unsigned, so a
                  // negative index is outside too
                  outside = compiler->compare( cmpI_GREATER_EQUAL, sJitTemp1.as(jtInt),
                                                                   sJitTemp0.star(jtInt, ArrayBase::lengthOffset()) );
               }
               else
               {
                  // See the aoSet path - a negative index passes the
                  // unsigned compares and the store lands before the buffer
                  outside = compiler->compare( cmpI_SIG_LESS, sJitTemp1.as(jtInt), (int)0 );

                  JumpId enoughLength = compiler->compare( cmpI_LESS, sJitTemp1.as(jtInt),
                                                                 sJitTemp0.star(jtInt, ArrayBase::lengthOffset()) );

                  // Not in length, but maybe enough range.  Signed, see the
                  // aoSet path - the allocated size can be -1
                  JumpId enoughAlloc = compiler->compare( cmpI_SIG_LESS, sJitTemp1.as(jtInt),
                                                                     sJitTemp0.star(jtInt, ArrayBase::allocOffset()) );

                  // result comes back in sJitTemp0
                  compiler->callNative( (void *)array_expand_size,  sJitTemp0, sJitTemp1 );
                  compiler->checkException();
                  // but need to reload sJitTemp1
                  compiler->move(sJitTemp1.as(jtInt), index);

                  compiler->comeFrom(enoughAlloc);
                  // Set length = index+1
                  compiler->add( sJitTemp0.star(jtInt, ArrayBase::lengthOffset()), sJitTemp1.as(jtInt), 1 );

                  compiler->comeFrom(enoughLength);
               }

               // sJitTemp0 = array
               // sJitTemp1 = index
               //  length, alloc have been checked


               #ifdef HXCPP_GC_GENERATIONAL
               if (hx::ContainsPointers<ELEM>())
                   compiler->move(sJitTemp2,sJitTemp0.as(jtPointer));
               #endif

               // sJitTemp0 = this->base
               compiler->move(sJitTemp0, sJitTemp0.star(jtPointer, ArrayBase::baseOffset()).as(jtPointer) );

               if (sizeof(ELEM)==1) // uchar, bool
               {
                  compiler->move( sJitTemp0.atReg(sJitTemp1).as(jtByte), tempVal );
               }
               else if (elemType==etString)
               {
                  compiler->mult( sJitTemp1, sJitTemp1.as(jtInt), (int)sizeof(String), false );
                  compiler->add( sJitTemp0, sJitTemp0.as(jtPointer), sJitTemp1);

                  compiler->move( sJitTemp0.star(jtInt), tempVal.as(jtInt) );
                  compiler->move( sJitTemp0.star(jtPointer, StringOffset::Ptr), tempVal.as(jtPointer) + StringOffset::Ptr );

                  #ifdef HXCPP_GC_GENERATIONAL
                  genWriteBarrier(compiler, sJitTemp2, tempVal.as(jtPointer) + StringOffset::Ptr );
                  #endif
               }
               else if (sizeof(ELEM)==2)
               {
                  compiler->move( sJitTemp0.atReg(sJitTemp1,1), tempVal );
               }
               else if (sizeof(ELEM)==4)
               {
                  compiler->move( sJitTemp0.atReg(sJitTemp1,2,elem4JitType<ELEM>()), tempVal );
                  #ifdef HXCPP_GC_GENERATIONAL
                  if (hx::ContainsPointers<ELEM>())
                     genWriteBarrier(compiler, sJitTemp2, tempVal );
                  #endif
               }
               else if (sizeof(ELEM)==8)
               {
                  compiler->move( sJitTemp0.atReg(sJitTemp1,3), tempVal );
                  #ifdef HXCPP_GC_GENERATIONAL
                  if (hx::ContainsPointers<ELEM>())
                     genWriteBarrier(compiler, sJitTemp2, tempVal );
                  #endif
               }
               else
               {
                  printf("Unknown element size\n");
               }

               // The skipped store still produces the right-hand side as the
               // expression result.  The string branch used to convert from
               // the stored slot; tempVal holds the same value.
               compiler->comeFrom(outside);
               if (destType!=etNull)
                  compiler->convert(tempVal, elemType, inDest, destType);

               break;
            }


         // Array<ELEM>
         case af__get:
            {
               JitTemp thisVal(compiler,jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               bool boxed = destType==etObject && (ExprType)ExprTypeOf<ELEM>::value!=etObject;
               if (boxed || destType==etNull || destType==etVoid)
                  genArrayCheck(compiler, thisVal, true);
               else
                  genNullReferenceExceptionCheck(compiler, thisVal);

               // An Int, Float, Bool or String element is boxed as __GetItem boxes it.
               //  An object array's element already is the object, so it is read in
               //  place below, as __GetItem reads it
               if (boxed)
               {
                  args[0]->genCode(compiler, sJitArg1, etInt);
                  compiler->callNative((void *)objGetIndex, thisVal, sJitArg1.as(jtInt));
                  compiler->convertReturnReg(etObject, inDest, destType);
                  return;
               }

               // sJitTemp0 = index
               args[0]->genCode(compiler, sJitTemp0, etInt);

               if (destType==etNull || destType==etVoid)
                  return;

               // sJitTemp1 = this
               compiler->move(sJitTemp1, thisVal);

               JumpId otherArray = genOtherArray(compiler, sJitTemp1, arrayVTable);
               LabelId arrayOk = compiler->addLabel();

               // Check length, for an unsafe get too: Vector and Bytes.fastGet
               //  pass on any position a script gives them
               JumpId lengthOk = compiler->compare( cmpI_LESS, sJitTemp0.as(jtInt),
                                                  sJitTemp1.star(jtInt, ArrayBase::lengthOffset()) );
               ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
               // Out of bounds - the element type's zero, as the interpreter
               //  and the other targets read it: an Int array's read as a
               //  String was "null", not "0"
               if ((elemType==etInt || elemType==etFloat) && (destType==etString || destType==etObject))
               {
                  compiler->move(sJitTemp2.as(jtInt), (int)0);
                  compiler->convert(sJitTemp2.as(jtInt), etInt, inDest, destType, isBoolElem());
               }
               else
                  compiler->returnNull(inDest, destType);
               JumpId writtenNull = compiler->jump();

               compiler->comeFrom(otherArray);
               JumpId gotOther = 0;
               if (elemType==etObject)
               {
                  // The array itself gives the element, an Int64 boxed
                  compiler->move(sJitArg1.as(jtInt), sJitTemp0.as(jtInt));
                  compiler->callNative( (void *)array_get_object, thisVal, sJitArg1.as(jtInt) );
                  compiler->checkException();
                  compiler->convertReturnReg(etObject, inDest, destType);
                  gotOther = compiler->jump();
               }
               else
               {
                  JitTemp index(compiler,jtInt);
                  compiler->move(index, sJitTemp0.as(jtInt));
                  genCheckOtherArray(compiler, thisVal, arrayType);
                  compiler->move(sJitTemp0.as(jtInt), index);
                  compiler->move(sJitTemp1, thisVal);
                  compiler->jump(arrayOk);
               }

               compiler->comeFrom(lengthOk);

               // sJitTemp0 = index
               // sJitTemp1 = this

               compiler->move(sJitTemp1, sJitTemp1.star(jtPointer, ArrayBase::baseOffset()).as(jtPointer) );
               // sJitTemp1 = this->base


               if (sizeof(ELEM)==1) // uchar, bool
               {
                  if (destType!=etInt || isMemoryVal(inDest) )
                  {
                     compiler->move( sJitTemp1.as(jtInt), sJitTemp1.atReg(sJitTemp0).as(jtByte) );
                     compiler->convert(sJitTemp1.as(jtInt), etInt, inDest, destType);
                  }
                  else
                     compiler->move( inDest.as(jtInt),  sJitTemp1.atReg(sJitTemp0).as(jtByte) );
               }
               else if (elemType==etString)
               {
                  compiler->mult( sJitTemp0.as(jtInt), sJitTemp0.as(jtInt), (int)sizeof(String), false );
                  compiler->add( sJitTemp0.as(jtPointer), sJitTemp1.as(jtPointer), sJitTemp0);
                  compiler->convert( sJitTemp0.star(jtString), etString, inDest, destType );
               }
               else if (sizeof(ELEM)==2)
               {
                  if (destType!=etInt || isMemoryVal(inDest))
                  {
                     compiler->move(sJitTemp1.as(jtInt),sJitTemp1.atReg(sJitTemp0,1).as(jtShort));
                     compiler->convert(sJitTemp1.as(jtInt),etInt, inDest, destType);
                  }
                  else
                     compiler->move( inDest.as(jtInt),  sJitTemp1.atReg(sJitTemp0).as(jtShort) );
               }
               else if (sizeof(ELEM)==4 && elemType==etFloat)
               {
                  compiler->move(sJitTempF0, sJitTemp1.atReg(sJitTemp0,2,jtFloat32) );
                  compiler->convert( sJitTempF0, elemType, inDest, destType );
               }
               else if (sizeof(ELEM)==4)
               {
                  if (destType!=elemType || isMemoryVal(inDest))
                  {
                     compiler->move(sJitTemp0.as(elemType==etObject ? jtPointer : jtInt), sJitTemp1.atReg(sJitTemp0,2) );
                     compiler->convert( sJitTemp0, elemType, inDest, destType );
                  }
                  else
                     compiler->move(inDest.as(jtInt), sJitTemp1.atReg(sJitTemp0,2) );
               }
               else if (sizeof(ELEM)==8)
               {
                  if (destType!=etObject || elemType!=etObject || isMemoryVal(inDest))
                  {
                     if (elemType==etFloat)
                     {
                        compiler->move(sJitTempF0, sJitTemp1.atReg(sJitTemp0,3) );
                        compiler->convert( sJitTempF0, elemType, inDest, destType );
                     }
                     else
                     {
                        compiler->move(sJitTemp0.as(jtPointer), sJitTemp1.atReg(sJitTemp0,3) );
                        compiler->convert( sJitTemp0, etObject, inDest, destType );
                     }
                  }
                  else
                     compiler->move(inDest.as(jtPointer), sJitTemp1.atReg(sJitTemp0,3) );
               }
               else
               {
                  printf("Unknown element size\n");
               }
               compiler->comeFrom(writtenNull);
               if (elemType==etObject)
                  compiler->comeFrom(gotOther);

               break;
            }


         // Array<ELEM>
         case afUnshift:
            {
               JitTemp thisVal(compiler, jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal);

               ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
               JitTemp val(compiler,getJitType(elemType));
               args[0]->genCode(compiler, val, elemType);

               compiler->callNative( (void *)runUnshift, thisVal, val );
               break;
            }

         // Array<ELEM>
         case afPop:
            {
               ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
               JitType jt = getJitType(elemType);

               // sJitTemp1 = this
               thisExpr->genCode(compiler, sJitTemp1.as(jtPointer), etObject);
               genArrayCheck(compiler, sJitTemp1.as(jtPointer));
               // sJitTemp0 = length
               compiler->move( sJitTemp0.as(jtInt), sJitTemp1.star(jtInt, ArrayBase::lengthOffset()) );

                  // Check length > 0 ...
               JumpId lengthOk = compiler->compare( cmpI_NOT_ZERO, sJitTemp0.as(jtInt), 0, 0);

               // Out of bounds - return null / zero
               compiler->returnNull(inDest, destType);
               JumpId writtenNull = compiler->jump();


               // sJitTemp1 = this
               //  index has been checked
               compiler->comeFrom(lengthOk);

               // sJitTemp0 = length
               compiler->sub( sJitTemp0.as(jtInt), sJitTemp0.as(jtInt), 1, false );
               // sJitTemp0 = index
               // Store reduced length...
               compiler->move(  sJitTemp1.star(jtInt, ArrayBase::lengthOffset()), sJitTemp0.as(jtInt) );

               // sJitTemp0 = index
               // sJitTemp1 = this

               compiler->move(sJitTemp1, sJitTemp1.star(jtPointer, ArrayBase::baseOffset()).as(jtPointer) );
               // sJitTemp1 = this->base


               if (sizeof(ELEM)==1 || sizeof(ELEM)==2 || elemType==etInt || elemType==etObject) // int-like
               {
                  int shift = sizeof(ELEM)==1 ? 0 : sizeof(ELEM)==2 ? 1 :  sizeof(ELEM)==4 ? 2 : 3;
                  JitType regType = elemType==etObject ? jtPointer : jtInt;
                  JitType jt = sizeof(ELEM)==1 ? jtByte : sizeof(ELEM)==2 ? jtShort : regType;
                  JitVal zero = elemType==etObject ? JitVal((void *)0) : JitVal(0);
                  if (destType==etNull || destType==etVoid)
                  {
                     compiler->move( sJitTemp1.atReg(sJitTemp0,shift).as(jt), zero );
                  }
                  else
                  {
                     compiler->move( sJitTemp2.as(regType), sJitTemp1.atReg(sJitTemp0,shift).as(jt) );
                     // zero out value...
                     compiler->move( sJitTemp1.atReg(sJitTemp0,shift).as(jt), zero );
                     compiler->convert(sJitTemp2.as(regType), elemType, inDest, destType, isBoolElem());
                  }
               }
               else if (sizeof(ELEM)==4 && elemType==etFloat)
               {
                  if (destType!=etNull && destType!=etVoid)
                     compiler->move( sJitTempF0, sJitTemp1.atReg(sJitTemp0,2,jtFloat32) );
                  compiler->move( sJitTemp1.atReg(sJitTemp0,2,jtInt), 0 );
                  if (destType!=etNull && destType!=etVoid)
                     compiler->convert( sJitTempF0, elemType, inDest, destType );
               }
               else if (elemType==etString)
               {
                  compiler->mult( sJitTemp0, sJitTemp0.as(jtInt), (int)sizeof(String), false );
                  compiler->add( sJitTemp0, sJitTemp1.as(jtPointer), sJitTemp0);

                  if (destType==etNull || destType==etVoid)
                  {
                     compiler->move( sJitTemp0.star(jtInt),  0 );
                     compiler->move( sJitTemp0.star(jtPointer) + StringOffset::Ptr,  0 );
                  }
                  else
                  {
                     JitTemp strVal(compiler,jtString);
                     compiler->convert(  sJitTemp0.star(jtString), etString, strVal, etString );
                     compiler->move( sJitTemp0.star(jtInt),  0 );
                     compiler->move( sJitTemp0.star(jtPointer) + StringOffset::Ptr,  0 );
                     compiler->convert( strVal, etString, inDest, destType );
                  }
               }
               else if (sizeof(ELEM)==8)
               {
                  if (destType==etVoid || destType==etNull)
                  {
                     if (sizeof(void*)==8)
                        compiler->move( sJitTemp1.atReg(sJitTemp0,3).as(jtPointer), (void *)0 );
                     else
                     {
                        compiler->bitOp(bitOpShiftL, sJitTemp0, sJitTemp0, 3);
                        compiler->move( sJitTemp1.atReg(sJitTemp0).as(jtInt), 0 );
                        compiler->add(sJitTemp0, sJitTemp0, 4);
                        compiler->move( sJitTemp1.atReg(sJitTemp0).as(jtInt), 0 );
                     }
                  }
                  else
                  {
                     // sJitTempF0 ?
                     JitType jt = getJitType(elemType);
                     JitTemp tmp(compiler, elemType);
                     compiler->move( tmp, sJitTemp1.atReg(sJitTemp0,3).as(jt) );

                     if (sizeof(void*)==8)
                        compiler->move( sJitTemp1.atReg(sJitTemp0,3).as(jtPointer), 0 );
                     else
                     {
                        compiler->bitOp(bitOpShiftL, sJitTemp0, sJitTemp0, 3);
                        compiler->move( sJitTemp1.atReg(sJitTemp0).as(jtInt), 0 );
                        compiler->add(sJitTemp0, sJitTemp0, 4);
                        compiler->move( sJitTemp1.atReg(sJitTemp0).as(jtInt), 0 );
                     }

                     compiler->convert(tmp,elemType, inDest, destType);
                  }
               }
               else
               {
                  printf("Unknown element size\n");
               }
               compiler->comeFrom(writtenNull);

               break;
            }

         // Array<ELEM>
         case afSort:
            {
               JitTemp thisVal(compiler, jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal);
               args[0]->genCode(compiler, sJitTemp1, etObject);
               compiler->callNative( (void *)runSort, thisVal, sJitTemp1 );
               compiler->checkException();
               break;
            }

         // Array<ELEM>
         case afJoin:
            {
               JitTemp thisVal(compiler, jtPointer);
               JitTemp value(compiler, jtString);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal, true);
               args[0]->genCode(compiler, value, etString);
               compiler->callNative( (void *)runJoin, thisVal, value );
               compiler->checkException();
               compiler->convert(value,etString, inDest, destType);
               break;
            }

         // Array<ELEM>
         case afContains:
            {
               JitTemp thisVal(compiler, jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal);

               ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
               JitTemp val(compiler,getJitType(elemType));
               args[0]->genCode(compiler, val, elemType);

               compiler->callNative( (void *)runContains, thisVal, val );

               compiler->convertReturnReg(etInt, inDest, destType, true);
               break;
            }

         // Array<ELEM>
         case afRemove:
            {
               JitTemp thisVal(compiler, jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal);

               ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
               JitTemp val(compiler,getJitType(elemType));
               args[0]->genCode(compiler, val, elemType);

               compiler->callNative( (void *)runRemove, thisVal, val );

               compiler->convertReturnReg(etInt, inDest, destType, true);
               break;
            }


         // Array<ELEM>
         case afIndexOf:
         case afLastIndexOf:
            {
               JitTemp thisVal(compiler, jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal);

               ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
               JitTemp val(compiler,getJitType(elemType));
               args[0]->genCode(compiler, val, elemType);

               args[1]->genCode(compiler, sJitArg2.as(jtPointer), etObject);

               compiler->callNative( (void *)runIndex, thisVal, val, sJitArg2.as(jtPointer) );

               compiler->convertReturnReg(etInt, inDest, destType);
               break;
            }

   
         // Array<ELEM>
         case afIterator:
            {
               thisExpr->genCode(compiler, sJitTemp0, etObject);
               genArrayCheck(compiler, sJitTemp0);
               compiler->callNative( (void *)runGetIteratator, sJitTemp0.as(jtPointer) );
               compiler->convertReturnReg(etObject, inDest, destType);
               break;
            }
         case afKeyValueIterator:
            {
               thisExpr->genCode(compiler, sJitTemp0, etObject);
               genArrayCheck(compiler, sJitTemp0);
               compiler->callNative( (void *)runGetKeyValueIteratator, sJitTemp0.as(jtPointer) );
               compiler->convertReturnReg(etObject, inDest, destType);
               break;
            }

         // Array<ELEM>
         case afInsert:
            {
               JitTemp thisVal(compiler, jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal);

               JitTemp pos(compiler, jtInt);
               args[0]->genCode(compiler, pos, etInt);

               ExprType elemType = (ExprType)ExprTypeOf<ELEM>::value;
               JitTemp val(compiler,getJitType(elemType));
               args[1]->genCode(compiler, val, elemType);

               compiler->callNative( (void *)runInsert, thisVal, pos, val );
               break;
            }

         // Array<ELEM>
         case afConcat:
            {
               JitTemp thisVal(compiler,jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal);
               args[0]->genCode(compiler, sJitArg1.as(jtPointer), etObject);
               compiler->callNative( (void *)runConcat, thisVal, sJitArg1.as(jtPointer));
               compiler->checkException();
               compiler->convertReturnReg(etObject, inDest, destType);
               break;
            }

         // Array<ELEM>
         case af__SetSizeExact:
            {
               JitTemp thisVal(compiler,jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal, true);
               args[0]->genCode(compiler, sJitArg1.as(jtInt), etInt);
               compiler->callNative( (void *)array_set_size_exact, thisVal, sJitArg1.as(jtInt));
               compiler->checkException();
               break;
            }

         case afResize:
            {
               JitTemp thisVal(compiler,jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal, true);
               args[0]->genCode(compiler, sJitArg1.as(jtInt), etInt);
               compiler->callNative( (void *)array_resize, thisVal, sJitArg1.as(jtInt));
               compiler->checkException();
               break;
            }

         // Array<ELEM>
         case afBlit:
            {
               // this, inDestElement, inSourceArray, inSourceElement, inElementCount, the ArrayType
               JitMultiArgs fargs(compiler, 6);
               thisExpr->genCode(compiler, fargs.arg(0,jtPointer), etObject);
               genArrayCheck(compiler, fargs.arg(0,jtPointer));
               args[0]->genCode(compiler, fargs.arg(1,jtInt), etInt);
               args[1]->genCode(compiler, fargs.arg(2,jtPointer), etObject);
               args[2]->genCode(compiler, fargs.arg(3,jtInt), etInt);
               args[3]->genCode(compiler, fargs.arg(4,jtInt), etInt);
               compiler->move(fargs.arg(5,jtInt), (int)arrayType);
               compiler->callNative( (void *)array_blit, fargs );
               compiler->checkException();
               break;
            }


         // Array<ELEM>
         case af__crement:
            {
               CrementOp op = (CrementOp)CREMENT::OP;

               JitTemp thisVal(compiler,jtPointer);
               thisExpr->genCode(compiler, thisVal, etObject);
               genArrayCheck(compiler, thisVal);

               // sJitTemp0 = index
               args[0]->genCode(compiler, sJitTemp1, etInt);

               if (destType==etVoid || destType==etNull)
               {
                  compiler->callNative( (void *)runElem, thisVal, sJitTemp1 );
                  compiler->checkException();
               }
               else if (destType==etInt)
               {
                  compiler->callNative( (void *)runIntCrement, thisVal, sJitTemp1 );
                  compiler->checkException();
                  compiler->move( inDest.as(jtInt), sJitReturnReg.as(jtInt) );
               }
               else if (destType==etFloat)
               {
                  JitTemp tempFloat(compiler, jtFloat);
                  JitVal dVal = isMemoryVal(inDest) ? inDest : tempFloat;
                  // The result goes where dVal is: a float in memory is passed by address
                  compiler->callNative( (void *)runFloatCrement, thisVal, sJitTemp1, dVal.as(jtFloat) );
                  compiler->checkException();
                  if (!isMemoryVal(inDest))
                     compiler->move(inDest.as(jtFloat), tempFloat);
               }
               else
               {
                  compiler->callNative( (void *)runObjCrement, thisVal, sJitTemp1 );
                  compiler->checkException();
                  compiler->convertReturnReg(etObject, inDest, destType);
               }
            }
            break;

         // Array<ELEM>
         case afReverse:
            thisExpr->genCode(compiler, sJitArg0.as(jtPointer), etObject);
            genArrayCheck(compiler, sJitArg0.as(jtPointer), true);
            compiler->callNative( (void *)runReverse, sJitArg0.as(jtPointer) );
            break;

         // Array<ELEM>
         case afShift:
            thisExpr->genCode(compiler, sJitArg0.as(jtPointer), etObject);
            genArrayCheck(compiler, sJitArg0.as(jtPointer));
            compiler->callNative( (void *)runShift, sJitArg0.as(jtPointer) );
            compiler->convertReturnReg(etObject, inDest, destType, isBoolElem() );
            break;


         // Array<ELEM>
         case afSlice:
            {
            JitTemp thisVal(compiler,jtPointer);
            thisExpr->genCode(compiler, thisVal, etObject);
            genArrayCheck(compiler, thisVal);

            JitTemp pos(compiler,jtInt);
            args[0]->genCode(compiler, pos, etInt);

            args[1]->genCode(compiler, sJitArg2.as(jtPointer), etObject);

            compiler->callNative( (void *)runSlice, thisVal, pos, sJitArg2.as(jtPointer) );

            compiler->convertReturnReg(etObject, inDest, destType);
            }
            break;


         // Array<ELEM>
         case afSplice:
            {
            JitTemp thisVal(compiler,jtPointer);
            thisExpr->genCode(compiler, thisVal, etObject);
            genArrayCheck(compiler, thisVal);

            JitTemp pos(compiler,jtInt);
            args[0]->genCode(compiler, pos, etInt);

            args[1]->genCode(compiler, sJitArg2.as(jtInt), etInt);

            if (destType==etNull || destType==etVoid)
               compiler->callNative( (void *)runRemoveRange, thisVal, pos, sJitArg2.as(jtInt) );
            else
            {
               compiler->callNative( (void *)runSplice, thisVal, pos, sJitArg2.as(jtInt) );
               compiler->convertReturnReg(etObject, inDest, destType);
            }

            }
            break;


         // Array<ELEM>
         case afToString:
            thisExpr->genCode(compiler, sJitArg0, etObject);
            genArrayCheck(compiler, sJitArg0, true);
            if (destType==etString)
            {
               compiler->callNative( (void *)runToString, sJitArg0, inDest);
               compiler->checkException();
            }
            else
            {
               JitTemp result(compiler, jtString);
               compiler->callNative( (void *)runToString, sJitArg0, result);
               compiler->checkException();
               compiler->convert(result, etString, inDest, destType );
            }
            break;


         // Array<ELEM>
         case afCopy:
            thisExpr->genCode(compiler, sJitArg0, etObject);
            genArrayCheck(compiler, sJitArg0);
            compiler->callNative( (void *)runCopy, sJitArg0);
            compiler->convertReturnReg(etObject, inDest, destType );
            break;

         // Array<ELEM>
         case afMap:
         case afFilter:
            {
            JitTemp thisVal(compiler,jtPointer);
            thisExpr->genCode(compiler, thisVal, etObject);
            genArrayCheck(compiler, thisVal);
            args[0]->genCode(compiler, sJitArg1.as(jtPointer), etObject);

            compiler->callNative( (void *)runProcess, thisVal, sJitArg1.as(jtPointer));
            compiler->checkException();
            compiler->convertReturnReg(etObject, inDest, destType );
            }
            break;



         default:
            compiler->traceStrings("ArrayBuiltin::",gArrayFuncNames[FUNC]);
      }
   }
   #endif
};


#define BasePtr(x) x
typedef cpp::VirtualArray_obj ArrayAnyImpl;
#define CALL(x) x


template<int BUILTIN,typename CREMENT>
CppiaExpr *TCreateArrayBuiltin(CppiaExpr *inSrc, ArrayType inType, CppiaExpr *thisExpr, Expressions &args, bool inUnsafe = false)
{
   if (gArrayArgCount[BUILTIN]!=args.size())
      throw "Bad arg count for array builtin";

   switch(inType)
   {
      case arrBool:
         return new ArrayBuiltin<bool,BUILTIN,CREMENT>(inSrc, thisExpr, args, inUnsafe);
      case arrUnsignedChar:
         return new ArrayBuiltin<unsigned char,BUILTIN,CREMENT>(inSrc, thisExpr, args, inUnsafe);
      case arrInt:
         return new ArrayBuiltin<int,BUILTIN,CREMENT>(inSrc, thisExpr, args, inUnsafe);
      case arrFloat:
         return new ArrayBuiltin<Float,BUILTIN,CREMENT>(inSrc, thisExpr, args, inUnsafe);
      case arrFloat32:
         return new ArrayBuiltin<float,BUILTIN,CREMENT>(inSrc, thisExpr, args, inUnsafe);
      case arrString:
         return new ArrayBuiltin<String,BUILTIN,CREMENT>(inSrc, thisExpr, args, inUnsafe);
      case arrObject:
         return new ArrayBuiltin<Dynamic,BUILTIN,CREMENT>(inSrc, thisExpr, args, inUnsafe);
      default:
         break;
   }
   throw "Unknown array type";
   return 0;
}


CppiaExpr *createArrayBuiltin(CppiaExpr *src, ArrayType inType, CppiaExpr *inThisExpr, String field,
                              Expressions &ioExpressions )
{
   if (inType==arrAny)
      return createArrayAnyBuiltin(src, inThisExpr, field, ioExpressions );


   if (field==HX_CSTRING("concat"))
      return TCreateArrayBuiltin<afConcat,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("copy"))
      return TCreateArrayBuiltin<afCopy,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("insert"))
      return TCreateArrayBuiltin<afInsert,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("iterator"))
      return TCreateArrayBuiltin<afIterator,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("keyValueIterator"))
      return TCreateArrayBuiltin<afKeyValueIterator,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("join"))
      return TCreateArrayBuiltin<afJoin,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("pop"))
      return TCreateArrayBuiltin<afPop,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("push"))
      return TCreateArrayBuiltin<afPush,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("contains"))
      return TCreateArrayBuiltin<afContains,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("remove"))
      return TCreateArrayBuiltin<afRemove,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("reverse"))
      return TCreateArrayBuiltin<afReverse,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("shift"))
      return TCreateArrayBuiltin<afShift,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("splice"))
      return TCreateArrayBuiltin<afSplice,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("slice"))
      return TCreateArrayBuiltin<afSlice,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("sort"))
      return TCreateArrayBuiltin<afSort,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("toString"))
      return TCreateArrayBuiltin<afToString,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("unshift"))
      return TCreateArrayBuiltin<afUnshift,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("map"))
      return TCreateArrayBuiltin<afMap,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("filter"))
      return TCreateArrayBuiltin<afFilter,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("indexOf"))
      return TCreateArrayBuiltin<afIndexOf,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("lastIndexOf"))
      return TCreateArrayBuiltin<afLastIndexOf,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("__get") || field==HX_CSTRING("__unsafe_get"))
      return TCreateArrayBuiltin<af__get,NoCrement>(src, inType, inThisExpr, ioExpressions, field==HX_CSTRING("__unsafe_get"));
   if (field==HX_CSTRING("__set") || field==HX_CSTRING("__unsafe_set"))
      return TCreateArrayBuiltin<af__set,NoCrement>(src, inType, inThisExpr, ioExpressions, field==HX_CSTRING("__unsafe_set"));
   if (field==HX_CSTRING("__SetSizeExact"))
      return TCreateArrayBuiltin<af__SetSizeExact,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("blit"))
      return TCreateArrayBuiltin<afBlit,NoCrement>(src, inType, inThisExpr, ioExpressions);
   if (field==HX_CSTRING("resize"))
      return TCreateArrayBuiltin<afResize,NoCrement>(src, inType, inThisExpr, ioExpressions);

   return 0;
}



} // end namespace hx
