#ifndef HX_TYPED_CALL_H
#define HX_TYPED_CALL_H

// Typed calls of Haxe function values.
//
//    TResult hx::callFunction<TResult>(const ::Dynamic &inFunction, inArgs...)
//
// calls inFunction, a function value, with inArgs, for a result of type TResult.
// It gives what calling inFunction through __run gives, with each argument boxed
// into the Dynamic that a parameter of Dynamic::operator() would hold and the
// Dynamic result converted to TResult as generated code converts one, by
// initialising a TResult from it (or dropping it, for void). A null inFunction
// throws as calling it does.
//
// A script closure whose function takes the arguments as their own types, and
// gives TResult as its own, is called without boxing either, and under the JIT
// through its compiled code directly. Arguments and results of other types still
// box where __run would have, so the closure and the caller see the same values.
//
// An argument that is an int, bool, double or ::String goes as it is; float,
// short, unsigned short, signed char, unsigned char, unsigned int, char16_t and
// char32_t as the int or double that their Dynamic holds; anything else as the
// Dynamic it converts to. TResult may be void, int, bool, double, ::String,
// ::Dynamic or any type a Dynamic converts to.
//
// Dynamic::operator() of a scriptable build calls this when one of its arguments
// is a number, a Bool or a String. HXCPP_TYPED_CALLS says it is there, for code
// that calls it directly. It is for API levels below 500, where function values
// run through __run; the cppia runtime's side of it is there at every level.

#include <utility>
#include <type_traits>

#if (HXCPP_API_LEVEL<500)
#define HXCPP_TYPED_CALLS 1
#endif

namespace hx
{

// What a typed call hands the cppia runtime: one slot for each argument, which
// the signature's kinds say how to read, and the address of the result
union TypedCallArg
{
   int intValue;
   bool boolValue;
   double floatValue;
   const ::String *stringValue;
   hx::Object *objectValue;
};

enum TypedCallKind
{
   typedCallVoid = 0,
   typedCallInt = 1,
   typedCallFloat = 2,
   typedCallString = 3,
   typedCallObject = 4,
   typedCallBool = 5,
};

// Each argument's slot. Anything with no slot of its own becomes the Dynamic that
// a parameter of Dynamic::operator() would have held, by the same conversion
template<typename T> struct TypedCallArgOf
{
   enum { kind = typedCallObject };
   static inline TypedCallArg make(const ::Dynamic &inValue) { TypedCallArg a; a.objectValue = inValue.mPtr; return a; }
};
template<typename T, int KIND> struct TypedCallIntArgOf
{
   enum { kind = KIND };
   static inline TypedCallArg make(T inValue) { TypedCallArg a; a.intValue = (int)inValue; return a; }
};
// The integer types Dynamic boxes as an Int of the same value
template<> struct TypedCallArgOf<int> : TypedCallIntArgOf<int,typedCallInt> { };
template<> struct TypedCallArgOf<short> : TypedCallIntArgOf<short,typedCallInt> { };
template<> struct TypedCallArgOf<unsigned short> : TypedCallIntArgOf<unsigned short,typedCallInt> { };
template<> struct TypedCallArgOf<signed char> : TypedCallIntArgOf<signed char,typedCallInt> { };
template<> struct TypedCallArgOf<unsigned char> : TypedCallIntArgOf<unsigned char,typedCallInt> { };
template<> struct TypedCallArgOf<unsigned int> : TypedCallIntArgOf<unsigned int,typedCallInt> { };
template<> struct TypedCallArgOf<char16_t> : TypedCallIntArgOf<char16_t,typedCallInt> { };
template<> struct TypedCallArgOf<char32_t> : TypedCallIntArgOf<char32_t,typedCallInt> { };
template<> struct TypedCallArgOf<bool>
{
   enum { kind = typedCallBool };
   static inline TypedCallArg make(bool inValue) { TypedCallArg a; a.boolValue = inValue; return a; }
};
template<> struct TypedCallArgOf<double>
{
   enum { kind = typedCallFloat };
   static inline TypedCallArg make(double inValue) { TypedCallArg a; a.floatValue = inValue; return a; }
};
// Dynamic boxes a float as the double of it
template<> struct TypedCallArgOf<float>
{
   enum { kind = typedCallFloat };
   static inline TypedCallArg make(float inValue) { TypedCallArg a; a.floatValue = inValue; return a; }
};
template<> struct TypedCallArgOf< ::String>
{
   enum { kind = typedCallString };
   static inline TypedCallArg make(const ::String &inValue) { TypedCallArg a; a.stringValue = &inValue; return a; }
};

// How the result comes back: what the script path wrote (get), or the Dynamic of
// the boxed call, converted as generated code initialises a TResult from one.
// A type with no kind of its own is converted from the Dynamic result either way
template<typename T> struct TypedCallResultOf
{
   enum { kind = typedCallObject };
   typedef hx::Object *Storage;
   static inline T convert(const ::Dynamic &inValue) { T result = inValue; return result; }
   static inline T get(hx::Object *inValue) { return convert(::Dynamic(inValue)); }
};
template<> struct TypedCallResultOf< ::Dynamic>
{
   enum { kind = typedCallObject };
   typedef hx::Object *Storage;
   static inline ::Dynamic convert(const ::Dynamic &inValue) { return inValue; }
   static inline ::Dynamic get(hx::Object *inValue) { return ::Dynamic(inValue); }
};
template<> struct TypedCallResultOf<int>
{
   enum { kind = typedCallInt };
   typedef int Storage;
   static inline int convert(const ::Dynamic &inValue) { int result = inValue; return result; }
   static inline int get(int inValue) { return inValue; }
};
template<> struct TypedCallResultOf<bool>
{
   enum { kind = typedCallBool };
   typedef bool Storage;
   static inline bool convert(const ::Dynamic &inValue) { bool result = inValue; return result; }
   static inline bool get(bool inValue) { return inValue; }
};
template<> struct TypedCallResultOf<double>
{
   enum { kind = typedCallFloat };
   typedef double Storage;
   static inline double convert(const ::Dynamic &inValue) { double result = inValue; return result; }
   static inline double get(double inValue) { return inValue; }
};
template<> struct TypedCallResultOf< ::String>
{
   enum { kind = typedCallString };
   typedef ::String Storage;
   static inline ::String convert(const ::Dynamic &inValue) { ::String result = inValue; return result; }
   static inline ::String get(const ::String &inValue) { return inValue; }
};

// A call's signature, as two compile-time ints: the count in the low 4 bits, then
// 3 bits for each argument's kind, and the result's kind in bits 28 to 30. The
// match code has a Bool as an Int, as a script function takes one, and no
// result: it is what a script function whose arguments are those types has
template<int SHIFT, typename... TArgs> struct TypedCallCodes
{
   enum { kinds = 0, match = 0 };
};
template<int SHIFT, typename TFirst, typename... TRest> struct TypedCallCodes<SHIFT, TFirst, TRest...>
{
   enum
   {
      kind = TypedCallArgOf<TFirst>::kind,
      kinds = (kind << SHIFT) | TypedCallCodes<SHIFT+3, TRest...>::kinds,
      match = (((int)kind==(int)typedCallBool ? (int)typedCallInt : (int)kind) << SHIFT) | TypedCallCodes<SHIFT+3, TRest...>::match,
   };
};
template<typename TResult, typename... TArgs> struct TypedCallSignature
{
   enum
   {
      count = sizeof...(TArgs),
      match = count | TypedCallCodes<4, TArgs...>::match,
      kinds = count | TypedCallCodes<4, TArgs...>::kinds | (TypedCallResultOf<TResult>::kind << 28),
   };
};
template<typename... TArgs> struct TypedCallSignature<void, TArgs...>
{
   enum
   {
      count = sizeof...(TArgs),
      match = count | TypedCallCodes<4, TArgs...>::match,
      kinds = count | TypedCallCodes<4, TArgs...>::kinds,
   };
};

// A typed call of at most this many arguments can take the script path
enum { typedCallMaxArgs = 8 };


// Set before main by the cppia runtime, which a scriptable build links: the vtable
// of its script closures, and the call that runs one, given the signature's match
// and kinds codes, the arguments and where its result goes (0 for void). Until
// then the vtable is null, which no object has. Code built against these headers
// calls them, so they keep this form
typedef void (*ScriptClosureTypedCall)(hx::Object *inClosure, int inMatch, int inKinds, const TypedCallArg *inArgs, void *outResult);
extern HXCPP_EXTERN_CLASS_ATTRIBUTES void *gScriptClosureVTable;
extern HXCPP_EXTERN_CLASS_ATTRIBUTES ScriptClosureTypedCall gScriptClosureTypedCall;
// The TypedCallKind of the result a script closure's function gives, when it takes
// exactly the arguments of the match code inMatch, or -1
typedef int (*ScriptClosureTypedResult)(hx::Object *inClosure, int inMatch);
extern HXCPP_EXTERN_CLASS_ATTRIBUTES ScriptClosureTypedResult gScriptClosureTypedResult;
// A run of typed calls of one script closure (hx::TypedCallRun): begin checks once
//  what a call through gScriptClosureTypedCall checks each time, and keeps in ioState
//  what each call needs, false where the calls cannot go straight to compiled code;
//  call then makes one such call. Either may be null, in a runtime without them
typedef bool (*ScriptClosureRunBegin)(hx::Object *inClosure, int inMatch, int inKinds, void **ioState);
typedef void (*ScriptClosureRunCall)(void *const *inState, hx::Object *inClosure, const TypedCallArg *inArgs, void *outResult);
extern HXCPP_EXTERN_CLASS_ATTRIBUTES ScriptClosureRunBegin gScriptClosureRunBegin;
extern HXCPP_EXTERN_CLASS_ATTRIBUTES ScriptClosureRunCall gScriptClosureRunCall;
enum { typedCallRunState = 4 };
// The compiled entry begin may keep in ioState[typedCallRunEntry], which makes a
//  call of the run in one go, given the context in ioState[0]: it gives 0 when it
//  made the call, and otherwise call makes it, or throws what it left, as it does
//  for a run without one
typedef int (*ScriptClosureRunEntry)(void *inCtx, hx::Object *inClosure, const TypedCallArg *inArgs, void *outResult);
enum { typedCallRunEntry = 3 };
// Where a typed call finds a script closure's compiled entry without calling into the
//  runtime, set with the rest: the offset in a closure of its function, and in that
//  function the offsets of its match code (an int) and of its first run entry, which
//  starts with the kinds it is for and then the entry. A call its entry did not make
//  (it gave inMade, not 0) is finished by gScriptClosureEntryNotMade, which is null in
//  a runtime without these
struct ScriptRunEntryHead
{
   int kinds;
   ScriptClosureRunEntry entry;
};
typedef void (*ScriptClosureEntryNotMade)(int inMade, hx::Object *inClosure, int inKinds, const TypedCallArg *inArgs, void *outResult);
extern HXCPP_EXTERN_CLASS_ATTRIBUTES ScriptClosureEntryNotMade gScriptClosureEntryNotMade;
extern HXCPP_EXTERN_CLASS_ATTRIBUTES int gScriptClosureFunctionOffset;
extern HXCPP_EXTERN_CLASS_ATTRIBUTES int gScriptFunctionMatchOffset;
extern HXCPP_EXTERN_CLASS_ATTRIBUTES int gScriptFunctionEntriesOffset;

// The first run entry of a script closure's function, when the function takes exactly
//  the arguments of inMatch and the entry is for inKinds, or null
inline ScriptClosureRunEntry scriptClosureEntry(hx::Object *inClosure, int inMatch, int inKinds)
{
   if (!gScriptClosureEntryNotMade)
      return 0;
   const char *function = *(const char *const *)((const char *)inClosure + gScriptClosureFunctionOffset);
   if (*(const int *)(function + gScriptFunctionMatchOffset)!=inMatch)
      return 0;
   const ScriptRunEntryHead *first = *(const ScriptRunEntryHead *const *)(function + gScriptFunctionEntriesOffset);
   return first && first->kinds==inKinds ? first->entry : 0;
}

#if (HXCPP_API_LEVEL<500)

// The calls Dynamic::operator() makes typed: 1 to 5 arguments, one of them a
// number, a Bool or a String. It deduces every parameter as the argument's own
// type, so it is never a worse match than the overloads taking each as a
// Dynamic, and a better one for that argument: no call becomes ambiguous, and a
// call of anything else keeps those overloads
template<typename... TArgs> struct AnyTypedCallArg : std::false_type { };
template<typename TFirst, typename... TRest> struct AnyTypedCallArg<TFirst, TRest...> : std::integral_constant<bool,
   (int)TypedCallArgOf<TFirst>::kind!=(int)typedCallObject || AnyTypedCallArg<TRest...>::value> { };
template<typename... TArgs> struct IsTypedCall : std::integral_constant<bool,
   (sizeof...(TArgs) >= 1) && (sizeof...(TArgs) <= 5) &&
   AnyTypedCallArg<typename std::decay<TArgs>::type...>::value> { };

// The call Dynamic::operator() makes, with each argument converted to a Dynamic
// as one of its parameters converts it: __run, or for more than 5 arguments __Run
// with an Array of them
template<bool MANY> struct TypedCallBoxedMany
{
   template<typename... TArgs>
   static inline ::Dynamic run(hx::Object *inFunction, TArgs &&... inArgs)
   {
      ::Dynamic function(inFunction);
      return function(std::forward<TArgs>(inArgs)...);
   }
};
template<> struct TypedCallBoxedMany<false>
{
   template<typename... TArgs>
   static inline ::Dynamic run(hx::Object *inFunction, TArgs &&... inArgs)
   {
      return inFunction->__run(std::forward<TArgs>(inArgs)...);
   }
};

template<typename TResult, bool SCRIPT_PATH> struct TypedCaller
{
   template<typename... TArgs>
   static inline TResult call(hx::Object *inFunction, TArgs &&... inArgs)
   {
      #ifdef HXCPP_SCRIPTABLE
      if (*(void **)inFunction==gScriptClosureVTable)
      {
         typedef TypedCallSignature<TResult, typename std::decay<TArgs>::type...> Signature;
         const TypedCallArg args[sizeof...(TArgs)+1] = { TypedCallArgOf<typename std::decay<TArgs>::type>::make(std::forward<TArgs>(inArgs))... };
         typename TypedCallResultOf<TResult>::Storage result;
         // Straight to the function's compiled entry when it has one for this call
         ScriptClosureRunEntry entry = scriptClosureEntry(inFunction, Signature::match, Signature::kinds);
         if (entry)
         {
            int made = entry(HX_CTX_GET, inFunction, args, &result);
            if (made!=0)
               gScriptClosureEntryNotMade(made, inFunction, Signature::kinds, args, &result);
         }
         else
            gScriptClosureTypedCall(inFunction, Signature::match, Signature::kinds, args, &result);
         return TypedCallResultOf<TResult>::get(result);
      }
      #endif
      return TypedCallResultOf<TResult>::convert(TypedCallBoxedMany<(sizeof...(TArgs)>5)>::run(inFunction, std::forward<TArgs>(inArgs)...));
   }
};

template<bool SCRIPT_PATH> struct TypedCaller<void, SCRIPT_PATH>
{
   template<typename... TArgs>
   static inline void call(hx::Object *inFunction, TArgs &&... inArgs)
   {
      #ifdef HXCPP_SCRIPTABLE
      if (*(void **)inFunction==gScriptClosureVTable)
      {
         typedef TypedCallSignature<void, typename std::decay<TArgs>::type...> Signature;
         const TypedCallArg args[sizeof...(TArgs)+1] = { TypedCallArgOf<typename std::decay<TArgs>::type>::make(std::forward<TArgs>(inArgs))... };
         ScriptClosureRunEntry entry = scriptClosureEntry(inFunction, Signature::match, Signature::kinds);
         if (entry)
         {
            int made = entry(HX_CTX_GET, inFunction, args, 0);
            if (made!=0)
               gScriptClosureEntryNotMade(made, inFunction, Signature::kinds, args, 0);
         }
         else
            gScriptClosureTypedCall(inFunction, Signature::match, Signature::kinds, args, 0);
         return;
      }
      #endif
      TypedCallBoxedMany<(sizeof...(TArgs)>5)>::run(inFunction, std::forward<TArgs>(inArgs)...);
   }
};

// Too many arguments for the signature codes: always the boxed call
template<typename TResult> struct TypedCaller<TResult, false>
{
   template<typename... TArgs>
   static inline TResult call(hx::Object *inFunction, TArgs &&... inArgs)
   {
      return TypedCallResultOf<TResult>::convert(TypedCallBoxedMany<true>::run(inFunction, std::forward<TArgs>(inArgs)...));
   }
};
template<> struct TypedCaller<void, false>
{
   template<typename... TArgs>
   static inline void call(hx::Object *inFunction, TArgs &&... inArgs)
   {
      TypedCallBoxedMany<true>::run(inFunction, std::forward<TArgs>(inArgs)...);
   }
};

template<typename TResult, typename... TArgs>
inline TResult callFunction(const ::Dynamic &inFunction, TArgs &&... inArgs)
{
   hx::Object *function = inFunction.mPtr;
   if (!function)
      ::Dynamic::ThrowBadFunctionError();
   return TypedCaller<TResult, (sizeof...(TArgs)<=typedCallMaxArgs)>::call(function, std::forward<TArgs>(inArgs)...);
}

// The kind of result, a TypedCallKind, that inFunction gives when it is a script
// closure whose function takes exactly arguments of the types TArgs, which
// hx::callFunction then passes without boxing any; -1 for any other function value.
// For code that would box arguments once to make many calls, such as Array.sort
template<typename... TArgs>
inline int scriptClosureResultKind(const ::Dynamic &inFunction)
{
   static_assert(sizeof...(TArgs)<=typedCallMaxArgs, "a typed call takes the script path with at most typedCallMaxArgs arguments");
   #ifdef HXCPP_SCRIPTABLE
   hx::Object *function = inFunction.mPtr;
   if (function && *(void **)function==gScriptClosureVTable)
      return gScriptClosureTypedResult(function, TypedCallSignature<void, typename std::decay<TArgs>::type...>::match);
   #endif
   return -1;
}

// Calls of one function value with arguments of the types TArgs, for host code that
// calls one many times, as Array.sort, map and filter do. Each call gives what
// hx::callFunction gives. A script closure whose calls go straight to its compiled
// code has that checked once, and each call then only puts the arguments and the
// captured variables in its frame and runs it, through the run's compiled entry
// where it has one
#if defined(_MSC_VER)
#define HX_TYPED_CALL_COLD __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#define HX_TYPED_CALL_COLD __attribute__((noinline))
#else
#define HX_TYPED_CALL_COLD
#endif

template<typename TResult, typename... TArgs>
class TypedCallRun
{
   ::Dynamic mFunction;
   void *mState[typedCallRunState];
   bool mRun;

   // A call of a run that cannot go straight to compiled code, out of line so that
   //  host code inlining the run's calls, as Array.sort does, keeps them small
   HX_TYPED_CALL_COLD TResult callOther(const TArgs &... inArgs)
   {
      return callFunction<TResult>(mFunction, inArgs...);
   }

public:
   explicit TypedCallRun(const ::Dynamic &inFunction) : mFunction(inFunction), mRun(false)
   {
      static_assert(sizeof...(TArgs)<=typedCallMaxArgs, "a typed call takes the script path with at most typedCallMaxArgs arguments");
      #ifdef HXCPP_SCRIPTABLE
      hx::Object *function = inFunction.mPtr;
      if (function && *(void **)function==gScriptClosureVTable && gScriptClosureRunBegin && gScriptClosureRunCall)
      {
         typedef TypedCallSignature<TResult, TArgs...> Signature;
         mRun = gScriptClosureRunBegin(function, Signature::match, Signature::kinds, mState);
      }
      #endif
   }

   inline TResult operator()(const TArgs &... inArgs)
   {
      #ifdef HXCPP_SCRIPTABLE
      if (mRun)
      {
         const TypedCallArg args[sizeof...(TArgs)+1] = { TypedCallArgOf<TArgs>::make(inArgs)... };
         typename TypedCallResultOf<TResult>::Storage result;
         ScriptClosureRunEntry entry = (ScriptClosureRunEntry)mState[typedCallRunEntry];
         if (!entry || entry(mState[0], mFunction.mPtr, args, &result)!=0)
            gScriptClosureRunCall(mState, mFunction.mPtr, args, &result);
         return TypedCallResultOf<TResult>::get(result);
      }
      #endif
      return callOther(inArgs...);
   }
};

// The calls a compiler writes for a call through a function value whose arguments
// are each exactly an Int, a Float or a Bool, and whose result is wanted as one of
// those or not at all (hxc does in a build with libhxcpp_typed_calls):
//
//    ::hx::callScript_<arguments><result>(inFunction, inArgs...)
//
// named by a letter for each argument's type, then one for the result's: i int,
// f Float, b bool, v for no result. callScript_fib takes a Float and an Int and
// gives a bool. Each is hx::callFunction with those types: a script closure taking
// exactly those types runs with the values as they are, and anything else runs
// through __run, its result converted as generated code converts a Dynamic. Up to
// 4 arguments
#define HX_SCRIPT_CALLS(NAME, PARAMS, ARGS) \
   inline int callScript_##NAME##i PARAMS { return ::hx::callFunction<int> ARGS; } \
   inline Float callScript_##NAME##f PARAMS { return ::hx::callFunction<Float> ARGS; } \
   inline bool callScript_##NAME##b PARAMS { return ::hx::callFunction<bool> ARGS; } \
   inline void callScript_##NAME##v PARAMS { ::hx::callFunction<void> ARGS; }
#define HX_SCRIPT_CALLS_EACH(M) M(i,int) M(f,Float) M(b,bool)

#define HX_SCRIPT_CALLS_1(A,TA) \
   HX_SCRIPT_CALLS(A, (const ::Dynamic &inFunction, TA a), (inFunction, a))
#define HX_SCRIPT_CALLS_2(A,TA,B,TB) \
   HX_SCRIPT_CALLS(A##B, (const ::Dynamic &inFunction, TA a, TB b), (inFunction, a, b))
#define HX_SCRIPT_CALLS_3(A,TA,B,TB,C,TC) \
   HX_SCRIPT_CALLS(A##B##C, (const ::Dynamic &inFunction, TA a, TB b, TC c), (inFunction, a, b, c))
#define HX_SCRIPT_CALLS_4(A,TA,B,TB,C,TC,D,TD) \
   HX_SCRIPT_CALLS(A##B##C##D, (const ::Dynamic &inFunction, TA a, TB b, TC c, TD d), (inFunction, a, b, c, d))

#define HX_SCRIPT_CALLS_2A(A,TA) HX_SCRIPT_CALLS_2(A,TA,i,int) HX_SCRIPT_CALLS_2(A,TA,f,Float) HX_SCRIPT_CALLS_2(A,TA,b,bool)
#define HX_SCRIPT_CALLS_3B(A,TA,B,TB) HX_SCRIPT_CALLS_3(A,TA,B,TB,i,int) HX_SCRIPT_CALLS_3(A,TA,B,TB,f,Float) HX_SCRIPT_CALLS_3(A,TA,B,TB,b,bool)
#define HX_SCRIPT_CALLS_3A(A,TA) HX_SCRIPT_CALLS_3B(A,TA,i,int) HX_SCRIPT_CALLS_3B(A,TA,f,Float) HX_SCRIPT_CALLS_3B(A,TA,b,bool)
#define HX_SCRIPT_CALLS_4C(A,TA,B,TB,C,TC) HX_SCRIPT_CALLS_4(A,TA,B,TB,C,TC,i,int) HX_SCRIPT_CALLS_4(A,TA,B,TB,C,TC,f,Float) HX_SCRIPT_CALLS_4(A,TA,B,TB,C,TC,b,bool)
#define HX_SCRIPT_CALLS_4B(A,TA,B,TB) HX_SCRIPT_CALLS_4C(A,TA,B,TB,i,int) HX_SCRIPT_CALLS_4C(A,TA,B,TB,f,Float) HX_SCRIPT_CALLS_4C(A,TA,B,TB,b,bool)
#define HX_SCRIPT_CALLS_4A(A,TA) HX_SCRIPT_CALLS_4B(A,TA,i,int) HX_SCRIPT_CALLS_4B(A,TA,f,Float) HX_SCRIPT_CALLS_4B(A,TA,b,bool)

HX_SCRIPT_CALLS(, (const ::Dynamic &inFunction), (inFunction))
HX_SCRIPT_CALLS_EACH(HX_SCRIPT_CALLS_1)
HX_SCRIPT_CALLS_EACH(HX_SCRIPT_CALLS_2A)
HX_SCRIPT_CALLS_EACH(HX_SCRIPT_CALLS_3A)
HX_SCRIPT_CALLS_EACH(HX_SCRIPT_CALLS_4A)

#undef HX_SCRIPT_CALLS_4A
#undef HX_SCRIPT_CALLS_4B
#undef HX_SCRIPT_CALLS_4C
#undef HX_SCRIPT_CALLS_3A
#undef HX_SCRIPT_CALLS_3B
#undef HX_SCRIPT_CALLS_2A
#undef HX_SCRIPT_CALLS_4
#undef HX_SCRIPT_CALLS_3
#undef HX_SCRIPT_CALLS_2
#undef HX_SCRIPT_CALLS_1
#undef HX_SCRIPT_CALLS_EACH
#undef HX_SCRIPT_CALLS

#endif

}

#endif
