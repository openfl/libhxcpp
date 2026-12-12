#ifndef INCLUDED_HX_SCRIPTABLE
#define INCLUDED_HX_SCRIPTABLE

#include <typeinfo>
#include <type_traits>
#include <exception>
#include <utility>
#include <string.h>
#ifdef __clang__
#pragma clang diagnostic ignored "-Winvalid-offsetof"
#endif


namespace hx
{

extern bool gEnableJit;
inline void EnableJit(bool inEnable) { gEnableJit = inEnable; }
// Whether the JIT compiles each script function when it is first called, rather than
// all of a module's functions when it loads. -D HXCPP_CPPIA_EAGER_JIT turns it off
extern bool gLazyJit;

#define HXCPP_CPPIA_SUPER_ARG(x) , (x)

struct ScriptNamedFunction : public ScriptFunction
{
   ScriptNamedFunction(const ScriptFunction &s) : ScriptFunction(s), name(0), isStatic(false), superExecute(0) { }

#if (HXCPP_API_LEVEL >= 500)
   ScriptNamedFunction(const char *inName=0,StackExecute inExe=0,const char *inSig=0, bool inIsStatic=false, StackExecute superExecute=0, bool inIsOverride=false)
      : ScriptFunction(inExe, inSig), name(inName), isStatic(inIsStatic), isOverride(inIsOverride), superExecute(superExecute)  { }
#else
   ScriptNamedFunction(const char *inName=0,StackExecute inExe=0,const char *inSig=0, bool inIsStatic=false, StackExecute superExecute=0)
      : ScriptFunction(inExe, inSig), name(inName), isStatic(inIsStatic), superExecute(superExecute)  { }
#endif

   const char *name;
   bool isStatic;
#if (HXCPP_API_LEVEL >= 500)
   bool isOverride;
#endif
   StackExecute superExecute;
};


// cppia frames pack values, so a Float can be at any 4-byte offset. memcpy
// reads and writes it there on every target, and compiles to a single load or
// store wherever the target allows that. The HXCPP_ALIGN_FLOAT version copied
// the two halves by hand and wrote only the high one, so on 32-bit ARM and
// Emscripten a Float stored in a frame kept a stale low half.
inline void SetFloatAligned(void *inPtr, const Float &inValue)
{
   memcpy(inPtr, &inValue, sizeof(Float));
}


inline Float GetFloatAligned(const void *inPtr)
{
   Float result;
   memcpy(&result, inPtr, sizeof(Float));
   return result;
}


inline void StackContext::pushFloat(Float f)
{
   SetFloatAligned(pointer, f);
   pointer += sizeof(Float);
}
inline void StackContext::pushString(const String &s)
{
   setSlot(pointer, s);
   pointer += sizeof(String);
}

inline void StackContext::pushObject(Dynamic d)
{
   setSlot(pointer, d.mPtr);
   pointer += sizeof(hx::Object *);
}

inline void StackContext::returnFloat(Float f)
{
   SetFloatAligned(frame, f);
}
inline void StackContext::returnString(const String &s)
{
   setSlot(frame, s);
}
inline void StackContext::returnObject(Dynamic d)
{
   setSlot(frame, d.mPtr);
}

inline hx::Object *StackContext::getThis(bool inCheckPtr)
{
   hx::Object *thiz = getSlot<hx::Object *>(frame);
   #ifdef HXCPP_CPPIA_CHECK_POINTER
      if (inCheckPtr)
      {
         if (!thiz) NullReference("This", false);
         #ifdef HXCPP_GC_CHECK_POINTER
         GCCheckPointer(thiz);
         #endif
      }
   #endif
   return thiz;
}


inline Float StackContext::getFloat(int inPos)
{
   return GetFloatAligned(frame+inPos);
}
inline String StackContext::getString(int inPos)
{
   return getSlot<String>(frame+inPos);
}
inline Dynamic StackContext::getObject(int inPos)
{
   return getSlot<hx::Object *>(frame+inPos);
}


enum SignatureChar
{
   sigVoid = 'v',
   sigBool = 'b',
   sigInt = 'i',
   sigFloat = 'f',
   sigString = 's',
   sigObject = 'o',
};


// The typed entries of a host instance method, which jitted script code calls
//  with the object and the arguments in registers (HX_SCRIPT_METHOD_ENTRIES, below)
struct ScriptMethodEntry
{
   const char *name;
   // The method's script signature, which a call's must equal
   const char *signature;
   void *virtualEntry;
   // Null for a C++ class with pure virtual methods
   void *superEntry;
   ScriptMethodEntry *next;
};
// Gives the runtime the entries of the methods of the scriptable class inName
HXCPP_EXTERN_CLASS_ATTRIBUTES
void ScriptableRegisterMethodEntries(String inName, ScriptMethodEntry *inEntries);


// A typed entry for a static function a script calls by name: one of a class
//  the host gives no binding for, such as an abstract's implementation class.
//  STATIC_HX_DEFINE_DYNAMIC_FUNC registers one for each static function's
//  Dynamic wrapper as it is first asked for, and a script calling the function
//  then reads and writes the values in its frame as a binding does. A type the
//  frame has no slot of its own for goes through Dynamic, as the wrapper
//  converts it
#if defined(_MSC_VER) ? (_MSC_VER >= 1900) : (__cplusplus >= 201103L)

#define HX_SCRIPT_STATIC_STUBS 1

struct ScriptStubInfo;
// Registers the entry, if it has one, for the Dynamic wrapper inThunk
HXCPP_EXTERN_CLASS_ATTRIBUTES
bool RegisterScriptStaticStub(void *inThunk, const ScriptStubInfo &inInfo);
// The entry registered for the static function inFunction, if it is one with an entry
HXCPP_EXTERN_CLASS_ATTRIBUTES
bool FindScriptStaticStub(hx::Object *inFunction, StackExecute &outExecute, const char *&outSignature);

// How a frame holds a value of type T
template<typename T> struct ScriptSlot
{
   enum { sig = sigObject, size = sizeof(hx::Object *) };
   static inline T get(const unsigned char *inSlot)
   {
      ::Dynamic value( StackContext::getSlot<hx::Object *>(inSlot) );
      return value;
   }
   static inline void put(StackContext *ctx, const T &inValue)
   {
      ::Dynamic value = inValue;
      ctx->returnObject(value);
   }
};
template<> struct ScriptSlot<int>
{
   enum { sig = sigInt, size = sizeof(int) };
   static inline int get(const unsigned char *inSlot) { return StackContext::getSlot<int>(inSlot); }
   static inline void put(StackContext *ctx, int inValue) { ctx->returnInt(inValue); }
};
template<> struct ScriptSlot<bool>
{
   enum { sig = sigBool, size = sizeof(int) };
   static inline bool get(const unsigned char *inSlot) { return StackContext::getSlot<int>(inSlot)!=0; }
   static inline void put(StackContext *ctx, bool inValue) { ctx->returnInt(inValue ? 1 : 0); }
};
template<> struct ScriptSlot<double>
{
   enum { sig = sigFloat, size = sizeof(double) };
   static inline double get(const unsigned char *inSlot) { return StackContext::getSlot<double>(inSlot); }
   static inline void put(StackContext *ctx, double inValue) { ctx->returnFloat(inValue); }
};
template<> struct ScriptSlot<float>
{
   enum { sig = sigFloat, size = sizeof(double) };
   static inline float get(const unsigned char *inSlot) { return (float)StackContext::getSlot<double>(inSlot); }
   static inline void put(StackContext *ctx, float inValue) { ctx->returnFloat(inValue); }
};
template<> struct ScriptSlot< ::String >
{
   enum { sig = sigString, size = sizeof(::String) };
   static inline ::String get(const unsigned char *inSlot) { return StackContext::getSlot< ::String >(inSlot); }
   static inline void put(StackContext *ctx, const ::String &inValue) { ctx->returnString(inValue); }
};

// An array of the element type wanted is passed as it is. A conversion from
//  Dynamic finds that with a dynamic_cast, which costs more than the call it is
//  for, so an exact one is known by its vtable and anything else is converted
//  as the wrapper converts it
template<typename E> struct ScriptSlot< ::Array<E> >
{
   enum { sig = sigObject, size = sizeof(hx::Object *) };
   static inline ::Array<E> get(const unsigned char *inSlot)
   {
      hx::Object *ptr = StackContext::getSlot<hx::Object *>(inSlot);
      static void *exact = *(void **)( ::Array_obj<E>::__new(0,0).mPtr );
      if (ptr && *(void **)ptr==exact)
         return ::Array<E>( (::Array_obj<E> *)ptr );
      ::Dynamic value(ptr);
      return value;
   }
   static inline void put(StackContext *ctx, const ::Array<E> &inValue)
   {
      ::Dynamic value = inValue;
      ctx->returnObject(value);
   }
};

template<typename T> struct ScriptPlain { typedef typename std::remove_cv<typename std::remove_reference<T>::type>::type type; };

// The type of argument K, and the offset of its slot from the first
template<int K, typename A0, typename... A> struct ScriptArgAt
{
   typedef typename ScriptArgAt<K-1, A...>::type type;
   enum { offset = ScriptSlot<typename ScriptPlain<A0>::type>::size + ScriptArgAt<K-1, A...>::offset };
};
template<typename A0, typename... A> struct ScriptArgAt<0, A0, A...>
{
   typedef typename ScriptPlain<A0>::type type;
   enum { offset = 0 };
};

template<int... I> struct ScriptIndices { };
template<int N, int... I> struct ScriptMakeIndices : ScriptMakeIndices<N-1, N-1, I...> { };
template<int... I> struct ScriptMakeIndices<0, I...> { typedef ScriptIndices<I...> type; };

template<typename F, F inFunction> struct ScriptStaticStub;

template<typename R, typename... A, R (*inFunction)(A...)>
struct ScriptStaticStub<R (*)(A...), inFunction>
{
   // The arguments start after the frame's slot for this, which a static leaves empty
   template<int... I>
   static inline R call(const unsigned char *inArgs, ScriptIndices<I...>)
   {
      return inFunction( ScriptSlot<typename ScriptArgAt<I, A...>::type>::get(inArgs + ScriptArgAt<I, A...>::offset)... );
   }
   static void CPPIA_CALL execute(StackContext *ctx)
   {
      ScriptSlot<typename ScriptPlain<R>::type>::put(ctx,
         call(ctx->frame + sizeof(hx::Object *), typename ScriptMakeIndices<(int)sizeof...(A)>::type()) );
   }
   static const char *signature()
   {
      static const char sig[] = { (char)ScriptSlot<typename ScriptPlain<R>::type>::sig, (char)ScriptSlot<typename ScriptPlain<A>::type>::sig..., 0 };
      return sig;
   }
};

template<typename... A, void (*inFunction)(A...)>
struct ScriptStaticStub<void (*)(A...), inFunction>
{
   template<int... I>
   static inline void call(const unsigned char *inArgs, ScriptIndices<I...>)
   {
      inFunction( ScriptSlot<typename ScriptArgAt<I, A...>::type>::get(inArgs + ScriptArgAt<I, A...>::offset)... );
   }
   static void CPPIA_CALL execute(StackContext *ctx)
   {
      call(ctx->frame + sizeof(hx::Object *), typename ScriptMakeIndices<(int)sizeof...(A)>::type());
   }
   static const char *signature()
   {
      static const char sig[] = { (char)sigVoid, (char)ScriptSlot<typename ScriptPlain<A>::type>::sig..., 0 };
      return sig;
   }
};

struct ScriptStubInfo
{
   StackExecute execute;
   const char *signature;
};

template<typename F, F inFunction>
inline ScriptStubInfo scriptStubInfo()
{
   ScriptStubInfo info = { &ScriptStaticStub<F, inFunction>::execute, ScriptStaticStub<F, inFunction>::signature() };
   return info;
}

// Each static function gets a probe, at namespace scope, whose get finds its
//  entry. A name with overloads, as some hand-written classes have, has no one
//  address to take, so it gets none and keeps the wrapper alone
#define HX_SCRIPT_STATIC_STUB_PROBE(class,func) \
struct __hx_stub_##class##func \
{ \
   template<typename T> static auto get(int) -> decltype(&T::func, ::hx::ScriptStubInfo()) \
      { return ::hx::scriptStubInfo<decltype(&T::func), &T::func>(); } \
   template<typename T> static ::hx::ScriptStubInfo get(...) \
      { ::hx::ScriptStubInfo none = { 0, 0 }; return none; } \
   template<typename T> static auto getEntry(int) -> decltype(&T::func, ::hx::ScriptStaticEntryInfo()) \
      { return ::hx::ScriptStaticEntryOf<decltype(&T::func), &T::func>::get(); } \
   template<typename T> static ::hx::ScriptStaticEntryInfo getEntry(...) \
      { ::hx::ScriptStaticEntryInfo none = { 0, 0 }; return none; } \
};

#define HX_SCRIPT_STATIC_STUB(class,func,thunk) \
   static bool __hx_script_stub = ::hx::RegisterScriptStaticStub( (void *)thunk, __hx_stub_##class##func::get<class>(0) ) && \
      ::hx::RegisterScriptStaticEntry( (void *)thunk, __hx_stub_##class##func::getEntry<class>(0) ); \
   (void)__hx_script_stub;


// Typed entries for a host instance method, which jitted script code calls with
//  the object and the arguments in registers. The method's script stub takes them
//  from the script frame and writes the result back there, and is reached through
//  a helper that catches what it throws. HX_DEFINE_DYNAMIC_FUNC makes a pair for
//  each method that takes up to three Ints, Bools, Floats or objects and gives one
//  of those or nothing: one calling the method virtually, as the stub does, and
//  one calling the class's own, as the stub for a super call does, which a C++
//  class with pure virtual methods does not get. A scriptable class gives the
//  runtime its methods' entries as it registers. An entry leaves what the method
//  throws in the context, as the helper does for a stub
#define HX_SCRIPT_METHOD_ENTRIES 1

// What an entry leaves in the context when the method throws inValue, or inText
HXCPP_EXTERN_CLASS_ATTRIBUTES void ScriptEntryThrew(hx::Object *inValue);
HXCPP_EXTERN_CLASS_ATTRIBUTES void ScriptEntryThrewText(const char *inText);

#define HX_SCRIPT_ENTRY_CATCH \
   catch(::Dynamic e) { ::hx::ScriptEntryThrew(e.mPtr); } \
   catch(const char *e) { ::hx::ScriptEntryThrewText(e); } \
   catch(const std::exception &e) { ::hx::ScriptEntryThrewText(e.what()); }

// How an entry takes and gives a value of type T, as the stub converts one: sig
//  is its script signature character, or 0 for a type an entry does not take
template<typename T> struct ScriptEntryValue { enum { sig = 0 }; };
template<> struct ScriptEntryValue<void> { enum { sig = sigVoid }; typedef void Raw; };
template<> struct ScriptEntryValue<int>
{
   enum { sig = sigInt };
   typedef int Raw;
   static inline int take(int inValue) { return inValue; }
   static inline int give(int inValue) { return inValue; }
};
template<> struct ScriptEntryValue<bool>
{
   enum { sig = sigBool };
   typedef int Raw;
   static inline bool take(int inValue) { return inValue!=0; }
   static inline int give(bool inValue) { return inValue ? 1 : 0; }
};
template<> struct ScriptEntryValue<double>
{
   enum { sig = sigFloat };
   typedef double Raw;
   static inline double take(double inValue) { return inValue; }
   static inline double give(double inValue) { return inValue; }
};
template<> struct ScriptEntryValue<float>
{
   enum { sig = sigFloat };
   typedef double Raw;
   static inline float take(double inValue) { return (float)inValue; }
   static inline double give(float inValue) { return inValue; }
};
template<> struct ScriptEntryValue< ::Dynamic >
{
   enum { sig = sigObject };
   typedef hx::Object *Raw;
   static inline ::Dynamic take(hx::Object *inValue) { return ::Dynamic(inValue); }
   static inline hx::Object *give(const ::Dynamic &inValue) { return inValue.mPtr; }
};
template<typename T> struct ScriptEntryValue< ::hx::ObjectPtr<T> >
{
   enum { sig = sigObject };
   typedef hx::Object *Raw;
   static inline ::hx::ObjectPtr<T> take(hx::Object *inValue) { ::hx::ObjectPtr<T> result = ::Dynamic(inValue); return result; }
   static inline hx::Object *give(const ::hx::ObjectPtr<T> &inValue) { return ::Dynamic(inValue).mPtr; }
};
template<typename E> struct ScriptEntryValue< ::Array<E> >
{
   enum { sig = sigObject };
   typedef hx::Object *Raw;
   static inline ::Array<E> take(hx::Object *inValue)
   {
      static void *exact = *(void **)( ::Array_obj<E>::__new(0,0).mPtr );
      if (inValue && *(void **)inValue==exact)
         return ::Array<E>( (::Array_obj<E> *)inValue );
      ::Dynamic value(inValue);
      return value;
   }
   static inline hx::Object *give(const ::Array<E> &inValue) { return ::Dynamic(inValue).mPtr; }
};

// The entries made for class C's methods, which HX_SCRIPTABLE_REGISTER_CLASS gives
//  the runtime
template<typename C> struct ScriptMethodEntries
{
   static ScriptMethodEntry *&head() { static ScriptMethodEntry *first = 0; return first; }
};

template<typename C> struct ScriptMethodEntryAdd
{
   ScriptMethodEntry entry;
   ScriptMethodEntryAdd(const ScriptMethodEntry &inEntry) : entry(inEntry)
   {
      if (entry.signature)
      {
         entry.next = ScriptMethodEntries<C>::head();
         ScriptMethodEntries<C>::head() = &entry;
      }
   }
};

template<typename... T> struct ScriptEntryKinds { enum { ok = 1 }; };
template<typename T0, typename... T> struct ScriptEntryKinds<T0, T...>
{
   enum { ok = ((int)ScriptEntryValue<typename ScriptPlain<T0>::type>::sig!=0) && (int)ScriptEntryKinds<T...>::ok };
};

// The entries for CALLER's method, whose type is F, on objects of class T.
//  CALLER::call<false> calls it virtually and CALLER::call<true> calls T's own
template<typename CALLER, typename T, typename R, typename... A>
struct ScriptMethodEntryCall
{
   typedef ScriptEntryValue<typename ScriptPlain<R>::type> Result;
   template<bool SUPER>
   static typename Result::Raw CPPIA_CALL entry(hx::Object *inThis, typename ScriptEntryValue<typename ScriptPlain<A>::type>::Raw... inArgs)
   {
      try
      {
         #ifdef HXCPP_CPPIA_CHECK_POINTER
         if (!inThis)
            NullReference("This", false);
         #endif
         return Result::give( CALLER::template call<SUPER>( static_cast<T *>(inThis), ScriptEntryValue<typename ScriptPlain<A>::type>::take(inArgs)... ) );
      }
      HX_SCRIPT_ENTRY_CATCH
      return typename Result::Raw();
   }
};
template<typename CALLER, typename T, typename... A>
struct ScriptMethodEntryCall<CALLER, T, void, A...>
{
   template<bool SUPER>
   static void CPPIA_CALL entry(hx::Object *inThis, typename ScriptEntryValue<typename ScriptPlain<A>::type>::Raw... inArgs)
   {
      try
      {
         #ifdef HXCPP_CPPIA_CHECK_POINTER
         if (!inThis)
            NullReference("This", false);
         #endif
         CALLER::template call<SUPER>( static_cast<T *>(inThis), ScriptEntryValue<typename ScriptPlain<A>::type>::take(inArgs)... );
      }
      HX_SCRIPT_ENTRY_CATCH
   }
};

template<bool OK, bool ABSTRACT, typename CALLER, typename T, typename R, typename... A>
struct ScriptMethodEntryMake
{
   static ScriptMethodEntry get(const char *) { ScriptMethodEntry none = { 0, 0, 0, 0, 0 }; return none; }
};
template<bool ABSTRACT, typename CALLER, typename T, typename R, typename... A>
struct ScriptMethodEntryMake<true, ABSTRACT, CALLER, T, R, A...>
{
   static ScriptMethodEntry get(const char *inName)
   {
      static const char sig[] = { (char)ScriptEntryValue<typename ScriptPlain<R>::type>::sig, (char)ScriptEntryValue<typename ScriptPlain<A>::type>::sig..., 0 };
      typedef ScriptMethodEntryCall<CALLER, T, typename ScriptPlain<R>::type, A...> Call;
      ScriptMethodEntry entry = { inName, sig, (void *)&Call::template entry<false>, superEntry(std::integral_constant<bool,ABSTRACT>()), 0 };
      return entry;
   }
   static void *superEntry(std::true_type) { return 0; }
   static void *superEntry(std::false_type)
   {
      typedef ScriptMethodEntryCall<CALLER, T, typename ScriptPlain<R>::type, A...> Call;
      return (void *)&Call::template entry<true>;
   }
};

template<typename CALLER, typename T, typename F> struct ScriptMethodEntryOf
{
   static ScriptMethodEntry get(const char *) { ScriptMethodEntry none = { 0, 0, 0, 0, 0 }; return none; }
};
template<typename CALLER, typename T, typename X, typename R, typename... A>
struct ScriptMethodEntryOf<CALLER, T, R (X::*)(A...)>
   : ScriptMethodEntryMake< (sizeof...(A)<=3) && (int)ScriptEntryKinds<R, A...>::ok, std::is_abstract<T>::value, CALLER, T, R, A...>
{
};

// A typed entry for a static function, which jitted script code calls with the
//  arguments in registers, for one that takes up to four Ints, Bools, Floats or
//  objects and gives one of those or nothing. The function's Dynamic wrapper
//  registers it with the stub, as it is first asked for
struct ScriptStaticEntryInfo
{
   void *entry;
   const char *signature;
};
HXCPP_EXTERN_CLASS_ATTRIBUTES
bool RegisterScriptStaticEntry(void *inThunk, const ScriptStaticEntryInfo &inInfo);
// The entry registered for the static function inFunction, if it has one
HXCPP_EXTERN_CLASS_ATTRIBUTES
bool FindScriptStaticEntry(hx::Object *inFunction, void *&outEntry, const char *&outSignature);

template<typename F, F inFunction> struct ScriptStaticEntryCall;
template<typename R, typename... A, R (*inFunction)(A...)>
struct ScriptStaticEntryCall<R (*)(A...), inFunction>
{
   typedef ScriptEntryValue<typename ScriptPlain<R>::type> Result;
   static typename Result::Raw CPPIA_CALL entry(typename ScriptEntryValue<typename ScriptPlain<A>::type>::Raw... inArgs)
   {
      try
      {
         return Result::give( inFunction( ScriptEntryValue<typename ScriptPlain<A>::type>::take(inArgs)... ) );
      }
      HX_SCRIPT_ENTRY_CATCH
      return typename Result::Raw();
   }
};
template<typename... A, void (*inFunction)(A...)>
struct ScriptStaticEntryCall<void (*)(A...), inFunction>
{
   static void CPPIA_CALL entry(typename ScriptEntryValue<typename ScriptPlain<A>::type>::Raw... inArgs)
   {
      try
      {
         inFunction( ScriptEntryValue<typename ScriptPlain<A>::type>::take(inArgs)... );
      }
      HX_SCRIPT_ENTRY_CATCH
   }
};

template<bool OK, typename F, F inFunction, typename R, typename... A> struct ScriptStaticEntryMake
{
   static ScriptStaticEntryInfo get() { ScriptStaticEntryInfo none = { 0, 0 }; return none; }
};
template<typename F, F inFunction, typename R, typename... A> struct ScriptStaticEntryMake<true, F, inFunction, R, A...>
{
   static ScriptStaticEntryInfo get()
   {
      static const char sig[] = { (char)ScriptEntryValue<typename ScriptPlain<R>::type>::sig, (char)ScriptEntryValue<typename ScriptPlain<A>::type>::sig..., 0 };
      ScriptStaticEntryInfo info = { (void *)&ScriptStaticEntryCall<F, inFunction>::entry, sig };
      return info;
   }
};

template<typename F, F inFunction> struct ScriptStaticEntryOf
{
   static ScriptStaticEntryInfo get() { ScriptStaticEntryInfo none = { 0, 0 }; return none; }
};
template<typename R, typename... A, R (*inFunction)(A...)>
struct ScriptStaticEntryOf<R (*)(A...), inFunction>
   : ScriptStaticEntryMake< (sizeof...(A)<=4) && (int)ScriptEntryKinds<R, A...>::ok, R (*)(A...), inFunction, R, A...>
{
};

// Each instance method's Dynamic wrapper makes its entries here, at namespace
//  scope. A name with overloads, as some hand-written classes have, has no one
//  address to take, so it gets none and keeps its stub
#define HX_SCRIPT_METHOD_ENTRY(class,func) \
namespace { struct __hx_entry_##class##func \
{ \
   template<bool SUPER, typename... A> static auto call(class *inObj, A &&... inArgs) -> typename std::enable_if<SUPER, decltype(inObj->class::func(std::forward<A>(inArgs)...))>::type \
      { return inObj->class::func(std::forward<A>(inArgs)...); } \
   template<bool SUPER, typename... A> static auto call(class *inObj, A &&... inArgs) -> typename std::enable_if<!SUPER, decltype(inObj->func(std::forward<A>(inArgs)...))>::type \
      { return inObj->func(std::forward<A>(inArgs)...); } \
   template<typename T> static auto get(int) -> decltype(&T::func, ::hx::ScriptMethodEntry()) \
      { return ::hx::ScriptMethodEntryOf<__hx_entry_##class##func, T, decltype(&T::func)>::get(#func); } \
   template<typename T> static ::hx::ScriptMethodEntry get(...) \
      { ::hx::ScriptMethodEntry none = { 0, 0, 0, 0, 0 }; return none; } \
}; } \
static ::hx::ScriptMethodEntryAdd<class> __hx_entry_add_##class##func( __hx_entry_##class##func::get<class>(0) );

#endif



struct AutoStack
{
   CppiaCtx *ctx;
   unsigned char *pointer;
   unsigned char *frame;

   AutoStack(CppiaCtx *inCtx) : ctx(inCtx)
   {
      frame = ctx->frame;
      pointer = ctx->pointer;
      ctx->frame = pointer;
   }
   AutoStack(CppiaCtx *inCtx,unsigned char *inPointer) : ctx(inCtx)
   {
      frame = ctx->frame;
      pointer = inPointer;
      ctx->frame = pointer;
   }

   ~AutoStack()
   {
      ctx->pointer = pointer;
      ctx->frame = frame;
   }
};





typedef hx::Object * (*ScriptableClassFactory)(void **inVTable,int inDataSize);
typedef hx::Object * (*ScriptableInterfaceFactory)(void **inVTable,::hx::Object *);

void ScriptableRegisterClass( String inName, int inBaseSize, ScriptNamedFunction *inFunctions, ScriptableClassFactory inFactory, ScriptFunction inConstruct);


void ScriptableRegisterInterface( String inName, ScriptNamedFunction *inFunctions, void *inInterfacePointers);
void ScriptableRegisterNameSlots(const char *inNames[], int inLength);

::String ScriptableToString(void *);
hx::Class ScriptableGetClass(void *);
int ScriptableGetType(void *);
void ScriptableMark(void *, hx::Object *, HX_MARK_PARAMS);
void ScriptableVisit(void *, hx::Object *, HX_VISIT_PARAMS);
bool ScriptableField(hx::Object *, const ::String &,hx::PropertyAccess inCallProp,Dynamic &outResult);
bool ScriptableField(hx::Object *, int inName,hx::PropertyAccess inCallProp,Float &outResult);
bool ScriptableField(hx::Object *, int inName,hx::PropertyAccess inCallProp,Dynamic &outResult);
void ScriptableGetFields(hx::Object *inObject, Array< ::String> &outFields);
bool ScriptableSetField(hx::Object *, const ::String &, Dynamic inValue,hx::PropertyAccess inCallProp, Dynamic &outValue);


class CppiaLoadedModule_obj : public ::hx::Object
{
public:
   virtual void run() = 0;
   virtual void boot() = 0;
   virtual ::hx::Class resolveClass( ::String inName) = 0;
   // Unregisters the module's classes and resources and clears its statics.
   // Its code is freed once nothing from it is in use (docs/CppiaModuleRelease.md).
   virtual void release() { }
};
typedef ::hx::ObjectPtr<CppiaLoadedModule_obj> CppiaLoadedModule;



} // End namespace hx

void __scriptable_load_neko(String inName);
void __scriptable_load_cppia(String inCode);
::hx::CppiaLoadedModule __scriptable_cppia_from_string(String inCode);
::hx::CppiaLoadedModule __scriptable_cppia_from_data(Array<unsigned char> inBytes);
// Teaches the cppia loader another script format. A script given to
// __scriptable_cppia_from_data or _from_string (Module.fromData and fromString,
// so Host.runFile too) that starts with inMagic, and not with CPPIA or CPPIB,
// goes to inTranslate as bytes, and the cppia that returns is loaded in its
// place: text as a String, or text or binary cppia as bytes. Registering a
// magic again replaces its translator, and null removes the format
void __scriptable_cppia_register_format(String inMagic, Dynamic inTranslate);
void __scriptable_load_neko_bytes(Array<unsigned char> inBytes);
void __scriptable_load_abc(Array<unsigned char> inBytes);
// Modules whose native memory has not been freed yet
int __scriptable_cppia_live_modules();
// Collects, then lists each released module still loaded, with what of it is
// still live: { module, instances: [{ name, count, bytes }], closures: { count,
// bytes } }. docs/CppiaModuleRelease.md says what each counts
Array<Dynamic> __scriptable_cppia_retained();
// Whether modules loaded now are compiled by the JIT: it is built in, enabled
// with cpp.cppia.Host.enableJit, and can get executable memory on this platform
bool __scriptable_cppia_jit_active();
// 16 hex digits standing for the classes, functions and fields this host gives
// scripts. A module with a "__cppia_host" resource loads only into the host
// whose fingerprint that resource holds
String __scriptable_host_fingerprint();
// The host functions that the scripts loaded so far call by name, each as
// "package.Class.function", sorted. Such a call looks the function up and boxes
// its arguments each time it runs: it is one cppia found no typed function for,
// as with a function whose name is overloaded in C++, or one whose class the
// script knows only as a private interface
Array<String> __scriptable_cppia_calls_by_name();
// Sets the size in bytes of the script stack, which holds script frames, for
// threads that attach from now on and for the calling thread if no script frame
// is on it (docs/ThreadsAndStacks.md). The size starts at HXCPP_CPPIA_STACK_SIZE,
// 128 KB by default
void __scriptable_cppia_set_stack_size(int inBytes);
// The size of the calling thread's script stack
int __scriptable_cppia_stack_size();
// Defined where the two calls above exist, for hosts that build against older
// runtimes too
#define HXCPP_CPPIA_STACK_SIZE_API 1

#define HX_SCRIPTABLE_REGISTER_INTERFACE(name,class) \
   ::hx::ScriptableRegisterInterface( HX_CSTRING(name), __scriptableFunctions, & class##_scriptable )

#ifdef HX_SCRIPT_METHOD_ENTRIES
#define HX_SCRIPTABLE_REGISTER_CLASS(name,class) \
   ::hx::ScriptableRegisterClass( HX_CSTRING(name), (int)offsetof(class##__scriptable,__scriptVTable) + sizeof(void *), __scriptableFunctions, class##__scriptable::__script_create, class##__scriptable::__script_construct ); \
   ::hx::ScriptableRegisterMethodEntries( HX_CSTRING(name), ::hx::ScriptMethodEntries<class>::head() )
#else
#define HX_SCRIPTABLE_REGISTER_CLASS(name,class) \
   ::hx::ScriptableRegisterClass( HX_CSTRING(name), (int)offsetof(class##__scriptable,__scriptVTable) + sizeof(void *), __scriptableFunctions, class##__scriptable::__script_create, class##__scriptable::__script_construct )
#endif


#ifdef HXCPP_VISIT_ALLOCS
#define SCRIPTABLE_VISIT_FUNCTION \
void __Visit(HX_VISIT_PARAMS) HXCPP_OVERRIDE { super::__Visit(HX_VISIT_ARG); ::hx::ScriptableVisit(__scriptVTable[-1],this,HX_VISIT_ARG); }
#else
#define SCRIPTABLE_VISIT_FUNCTION
#endif


/*
 * A Haxe `toString` with parameters, whatever they are, compiles to a C++ overload that
 * hides `hx::Object::toString()` without overriding it. In a class that inherits it,
 * `__superString` is that class, so `__superString::toString()` does not compile.
 * Native code calling `toString()` on such an object reaches `hx::Object::toString()`,
 * so the scriptable wrapper calls that one in this case.
 */
template<typename T>
inline auto _hx_scriptable_super_toString(T *inSelf, int) -> decltype(inSelf->T::toString(), ::String())
{
   return inSelf->T::toString();
}

template<typename T>
inline ::String _hx_scriptable_super_toString(T *inSelf, ...)
{
   return inSelf->::hx::Object::toString();
}


#define HX_DEFINE_SCRIPTABLE(ARG_LIST) \
   inline void *operator new( size_t inSize, int inExtraDataSize ) \
   { \
      return ::hx::InternalNew(inSize + inExtraDataSize,true); \
   } \
   inline void operator delete(void *,int) {} \
   public: \
   void **__scriptVTable; \
   static ::hx::Object *__script_create(void **inVTable, int inExtra) { \
    __ME *result = new (inExtra) __ME(); \
    result->__scriptVTable = inVTable; \
   return result; } \
   void ** __GetScriptVTable() HXCPP_OVERRIDE { return __scriptVTable; } \
   ::String toString() HXCPP_OVERRIDE {  if (__scriptVTable[0] ) \
     { ::hx::CppiaCtx *ctx = ::hx::CppiaCtx::getCurrent(); ::hx::AutoStack a(ctx); ctx->pushObject(this); return ctx->runString(__scriptVTable[0]); } \
      else return _hx_scriptable_super_toString<__superString>(static_cast<__superString *>(this), 0); } \
   ::String __ToString() const HXCPP_OVERRIDE { return ::hx::ScriptableToString(__scriptVTable[-1]); } \
   ::hx::Class __GetClass() const HXCPP_OVERRIDE { return ::hx::ScriptableGetClass(__scriptVTable[-1]); } \
   int __GetType() const HXCPP_OVERRIDE { return ::hx::ScriptableGetType(__scriptVTable[-1]); } \
   void __Mark(HX_MARK_PARAMS) HXCPP_OVERRIDE { super::__Mark(HX_MARK_ARG); ::hx::ScriptableMark(__scriptVTable[-1],this,HX_MARK_ARG); } \
   SCRIPTABLE_VISIT_FUNCTION



#define HX_DEFINE_SCRIPTABLE_INTERFACE \
   void **__scriptVTable; \
   ::Dynamic mDelegate; \
   ::hx::Object *__GetRealObject() { return mDelegate.mPtr; } \
   SCRIPTABLE_VISIT_FUNCTION \
   void ** __GetScriptVTable() { return __scriptVTable; } \
   public: \
   static ::hx::Object *__script_create(void **inVTable,::hx::Object *inDelegate) { \
    __ME *result = new __ME(); \
    result->__scriptVTable = inVTable; \
    result->mDelegate = inDelegate; \
    return result; }



#define HX_DEFINE_SCRIPTABLE_DYNAMIC \
 \
	::hx::Val __Field(const ::String &inName,::hx::PropertyAccess inCallProp) HXCPP_OVERRIDE \
      { ::Dynamic result; if (::hx::ScriptableField(this,inName,inCallProp,result)) return result; return super::__Field(inName,inCallProp); } \
	::Float __INumField(int inFieldID) \
		{ ::Float result; if (::hx::ScriptableField(this,inFieldID,::hx::paccAlways,result)) return result; return super::__INumField(inFieldID); } \
	::Dynamic __IField(int inFieldID) \
		{ ::Dynamic result; if (::hx::ScriptableField(this,inFieldID,::hx::paccAlways,result)) return result; return super::__IField(inFieldID); } \
   ::hx::Val __SetField(const ::String &inName,const ::hx::Val &inValue,::hx::PropertyAccess inCallProp) HXCPP_OVERRIDE \
   { \
      ::Dynamic value; \
      if (::hx::ScriptableSetField(this, inName, inValue,inCallProp,value)) \
         return value; \
		return super::__SetField(inName,inValue,inCallProp); \
   } \
	void __GetFields(::Array< ::String> &outFields) HXCPP_OVERRIDE \
		{ super::__GetFields(outFields); ::hx::ScriptableGetFields(this,outFields); }




#include <hx/ScriptCall.h>

#endif
