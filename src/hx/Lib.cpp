#include <hxcpp.h>

#include <stdio.h>
#include <string>
#include <map>
#include <vector>
#include <stdlib.h>
#include <mutex>

// The loader's statics are allocated once and never destroyed: a thread still
// running when the process exits could otherwise use them after their
// destructors ran (#371)

// The last dlopen/LoadLibrary failure detail for the final error message
static std::string &sgLastLoadError = *new std::string();

#ifdef ANDROID
#include <android/log.h>
#include <unistd.h>
#endif

#if (defined (IPHONE) || defined(__EMSCRIPTEN__) || defined(STATIC_LINK) || defined(APPLETV) ) && \
	!defined(HXCPP_DLL_IMPORT) && (!defined(HXCPP_DLL_EXPORT) || defined(HXCPP_SCRIPTABLE) )
#define HXCPP_NO_DYNAMIC_LOADING
#elif !defined(ANDROID) && !defined(HX_WINRT) && !defined(IPHONE) && !defined(__EMSCRIPTEN__) && \
	!defined(STATIC_LINK) && !defined(APPLETV)
#define HXCPP_TRY_HAXELIB
#endif

#ifdef HXCPP_TRY_HAXELIB
#include <sys/types.h>
#include <sys/stat.h>
#endif
#if defined(BLACKBERRY)
using namespace std;
#endif
#ifdef HXCPP_LOAD_DEBUG
bool gLoadDebug = true;
#else
bool gLoadDebug = false;
#endif

#ifdef HXCPP_NO_DYNAMIC_LOADING

typedef void *Module;
Module hxLoadLibrary(const String &) { return 0; }
void hxFreeLibrary(Module) { }

#elif defined _WIN32

#include <windows.h>
typedef HMODULE Module;

#ifdef HX_WINRT
Module hxLoadLibrary(String inLib) { return LoadPackagedLibrary(inLib.__WCStr(),0); }
#else // Windows, not WinRT
Module hxLoadLibrary(String inLib)
{
   // LoadLibraryW looks for any relative path, ./std.ndll included, along
   // the whole DLL search path, PATH among it, so the loader's ./ entry
   // found Neko's own std.ndll in C:\HaxeToolkit\neko (libhxcpp #518).  A
   // name with a separator is a path here, as it is to dlopen: it is made
   // absolute, which also gives LoadLibraryW the backslashes it asks for.
   // Only a bare name goes through the system's search
   const wchar_t *name = inLib.__WCStr();
   std::wstring fullPath;
   if (wcschr(name, L'/') || wcschr(name, L'\\'))
   {
      DWORD len = GetFullPathNameW(name, 0, 0, 0);
      if (len)
      {
         fullPath.resize(len);
         len = GetFullPathNameW(name, len, &fullPath[0], 0);
         fullPath.resize(len);
         if (len)
            name = fullPath.c_str();
      }
   }
   HMODULE result = LoadLibraryW(name);
   if (!result)
   {
      // Distinguish not-found from wrong-bitness/missing-dependency
      DWORD err = GetLastError();
      char buf[64];
      snprintf(buf, sizeof(buf), "Windows error %lu", (unsigned long)err);
      sgLastLoadError = buf;
      if (gLoadDebug)
         printf("Error loading library: (%S) %s\n", inLib.__WCStr(), buf);
   }
   else if (gLoadDebug)
   {
      wchar_t file[MAX_PATH];
      DWORD len = GetModuleFileNameW(result, file, MAX_PATH);
      if (len>0 && len<MAX_PATH)
         printf("Loaded module : %S (%S).\n", inLib.__WCStr(), file);
      else
         printf("Loaded module : %S.\n", inLib.__WCStr());
   }
   return result;
}
#endif

void *hxFindSymbol(Module inModule, const char *inSymbol) { return (void *)GetProcAddress(inModule,inSymbol); }

void hxFreeLibrary(Module inModule) { FreeLibrary(inModule); }

#else

typedef void *Module;

#include <dlfcn.h>
typedef void *Module;
Module hxLoadLibrary(String inLib)
{
   int flags = RTLD_GLOBAL;
   #if defined(HXCPP_RTLD_LAZY) || defined(IPHONE) || defined(__EMSCRIPTEN__) || defined(STATIC_LINK) || defined(APPLETV)
   flags |= RTLD_LAZY;
   #else
   flags |= RTLD_NOW;
   #endif
   
   Module result = dlopen(inLib.__CStr(), flags);
   if (!result)
   {
      // dlerror() clears its state - read once
      const char *err = dlerror();
      if (err)
         sgLastLoadError = err;
   }
   if (gLoadDebug)
   {
#ifdef HX_WINRT
      if (result)
         WINRT_LOG("Loaded : %s.\n", inLib.__CStr());
      else
         WINRT_LOG("Error loading library: (%s) %s\n", inLib.__CStr(), sgLastLoadError.c_str());
#else
      if (result)
         printf("Loaded : %s.\n", inLib.__CStr());
      else
         printf("Error loading library: (%s) %s\n", inLib.__CStr(), sgLastLoadError.c_str());
#endif
   }
   return result;
}
void *hxFindSymbol(Module inModule, const char *inSymbol) { return dlsym(inModule,inSymbol); }

void hxFreeLibrary(Module inModule) { dlclose(inModule); }

#endif

typedef std::map<std::string,Module> LoadedModule;

static LoadedModule &sgLoadedModule = *new LoadedModule();
typedef std::vector<Module> ModuleList;
static ModuleList &sgOrderedModules = *new ModuleList();

typedef hx::Object * (*prim_0)();
typedef hx::Object * (*prim_1)(hx::Object *);
typedef hx::Object * (*prim_2)(hx::Object *,hx::Object *);
typedef hx::Object * (*prim_3)(hx::Object *,hx::Object *,hx::Object *);
typedef hx::Object * (*prim_4)(hx::Object *,hx::Object *,hx::Object *,hx::Object *);
typedef hx::Object * (*prim_5)(hx::Object *,hx::Object *,hx::Object *,hx::Object *,hx::Object *);
typedef hx::Object * (*prim_mult)(hx::Object **inArray,int inArgs);

typedef void *(*FundFunc)(); 


class ExternalPrimitive : public hx::Object
{
public:
   HX_IS_INSTANCE_OF enum { _hx_ClassId = hx::clsIdExternalPrimitive };

   inline void *operator new( size_t inSize )
     { return hx::InternalCreateConstBuffer(0,(int)inSize); }
   void operator delete( void *) { }

   ExternalPrimitive(void *inProc,int inArgCount,const String &inName) :
       mProc(inProc), mArgCount(inArgCount), mName(inName.makePermanent())
   {
     functionName = ("extern::cffi "+mName).makePermanent().raw_ptr();
   }

   int __GetType() const HXCPP_OVERRIDE { return vtFunction; }
   String __ToString() const HXCPP_OVERRIDE { return mName; }
#if (HXCPP_API_LEVEL<500)
   Dynamic __run() HXCPP_OVERRIDE
   {
       HX_STACK_FRAME(hx::EXTERN_CLASS_NAME, "cffi", 0, functionName, __FILE__, __LINE__, 0);
       if (mArgCount != 0) throw HX_INVALID_ARG_COUNT;
       if (mProc == 0) hx::Throw(HX_NULL_FUNCTION_POINTER);
       return ((prim_0)mProc)();
   }
   Dynamic __run(D a) HXCPP_OVERRIDE
   {
       HX_STACK_FRAME(hx::EXTERN_CLASS_NAME, "cffi", 0, functionName, __FILE__, __LINE__, 0);
       if (mArgCount != 1) throw HX_INVALID_ARG_COUNT;
       if (mProc == 0) hx::Throw(HX_NULL_FUNCTION_POINTER);
       return ((prim_1)mProc)(a.GetPtr());
   }
   Dynamic __run(D a, D b) HXCPP_OVERRIDE
   {
       HX_STACK_FRAME(hx::EXTERN_CLASS_NAME, "cffi", 0, functionName, __FILE__, __LINE__, 0);
       if (mArgCount != 2) throw HX_INVALID_ARG_COUNT;
       if (mProc == 0) hx::Throw(HX_NULL_FUNCTION_POINTER);
       return ((prim_2)mProc)(a.GetPtr(), b.GetPtr());
   }
   Dynamic __run(D a, D b, D c) HXCPP_OVERRIDE
   {
       HX_STACK_FRAME(hx::EXTERN_CLASS_NAME, "cffi", 0, functionName, __FILE__, __LINE__, 0);
       if (mArgCount != 3) throw HX_INVALID_ARG_COUNT;
       if (mProc == 0) hx::Throw(HX_NULL_FUNCTION_POINTER);
       return ((prim_3)mProc)(a.GetPtr(), b.GetPtr(), c.GetPtr());
   }
   Dynamic __run(D a, D b, D c, D d) HXCPP_OVERRIDE
   {
       HX_STACK_FRAME(hx::EXTERN_CLASS_NAME, "cffi", 0, functionName, __FILE__, __LINE__, 0);
       if (mArgCount != 4) throw HX_INVALID_ARG_COUNT;
       if (mProc == 0) hx::Throw(HX_NULL_FUNCTION_POINTER);
       return ((prim_4)mProc)(a.GetPtr(), b.GetPtr(), c.GetPtr(), d.GetPtr());
   }
   Dynamic __run(D a, D b, D c, D d, D e) HXCPP_OVERRIDE
   {
       HX_STACK_FRAME(hx::EXTERN_CLASS_NAME, "cffi", 0, functionName, __FILE__, __LINE__, 0);
       if (mArgCount != 5) throw HX_INVALID_ARG_COUNT;
       if (mProc == 0) hx::Throw(HX_NULL_FUNCTION_POINTER);
       return ((prim_5)mProc)(a.GetPtr(), b.GetPtr(), c.GetPtr(), d.GetPtr(), e.GetPtr());
   }

   Dynamic __Run(const Array<Dynamic>& inArgs) HXCPP_OVERRIDE
   {
       HX_STACK_FRAME(hx::EXTERN_CLASS_NAME, "cffi", 0, functionName, __FILE__, __LINE__, 0);
       if (mArgCount != -1 && mArgCount != inArgs->length)
           throw HX_INVALID_ARG_COUNT;
       if (mProc == 0) hx::Throw(HX_NULL_FUNCTION_POINTER);
       return ((prim_mult)mProc)((hx::Object**)inArgs->GetBase(), inArgs->length);
   }
#else
   Dynamic __Run(const Array<Dynamic>& inArgs) override
   {
       HX_STACK_FRAME(hx::EXTERN_CLASS_NAME, "cffi", 0, functionName, __FILE__, __LINE__, 0);

       if (mArgCount != -1 && mArgCount != inArgs->length)
       {
           throw HX_INVALID_ARG_COUNT;
       }
       if (mProc == 0)
       {
           hx::Throw(HX_NULL_FUNCTION_POINTER);
       }

       switch (mArgCount)
       {
       case 0:
           return ((prim_0)mProc)();

       case 1:
           return ((prim_1)mProc)(inArgs[0].GetPtr());

       case 2:
           return ((prim_2)mProc)(inArgs[0].GetPtr(), inArgs[1].GetPtr());

       case 3:
           return ((prim_3)mProc)(inArgs[0].GetPtr(), inArgs[1].GetPtr(), inArgs[2].GetPtr());

       case 4:
           return ((prim_4)mProc)(inArgs[0].GetPtr(), inArgs[1].GetPtr(), inArgs[2].GetPtr(), inArgs[3].GetPtr());

       case 5:
           return ((prim_5)mProc)(inArgs[0].GetPtr(), inArgs[1].GetPtr(), inArgs[2].GetPtr(), inArgs[3].GetPtr(), inArgs[4].GetPtr());

       default:
           return ((prim_mult)mProc)((hx::Object**)inArgs->GetBase(), inArgs->length);
       }
   }
#endif
   int __Compare(const hx::Object *inRHS) const HXCPP_OVERRIDE
   {
      const ExternalPrimitive *other = dynamic_cast<const ExternalPrimitive *>(inRHS);
      if (!other)
         return -1;
      // 0 means equal - returning the boolean made == true exactly when
      // the procs differed
      if (mProc==other->mProc)
         return 0;
      return mProc<other->mProc ? -1 : 1;
   }

   int __ArgCount() const HXCPP_OVERRIDE { return mArgCount; }


   void        *mProc;
   int         mArgCount;
   String      mName;
   const char* functionName;
};


namespace
{
typedef std::map<String,ExternalPrimitive *> LoadedMap;
LoadedMap &sLoadedMap = *new LoadedMap();

// The whole loader (module registry, prim cache, search paths, registered
// prims) was unsynchronized although any thread can call cpp.Lib.load.
// Recursive: dlopen runs the module's static initializers, which call
// __hxcpp_register_prim on this same thread
std::recursive_mutex &LoaderMutex()
{
   static std::recursive_mutex *m = new std::recursive_mutex();
   return *m;
}

// Takes the loader lock from a Haxe thread.  The holder allocates (strings,
// the primitive objects) and runs dlopen, and a collection waits for every
// thread to pause, so a thread blocked here must wait inside a GC free zone
// or the two would wait for each other forever.
struct LoaderLock
{
   LoaderLock()
   {
      if (!LoaderMutex().try_lock())
      {
         bool entered = hx::TryGCFreeZone();
         LoaderMutex().lock();
         if (entered)
            hx::ExitGCFreeZone();
      }
   }
   ~LoaderLock() { LoaderMutex().unlock(); }
};
}


typedef void (*SetLoaderProcFunc)(void *(*)(const char *));
typedef void *(*GetNekoEntryFunc)();
typedef void (*NekoEntryFunc)();


#ifdef HXCPP_TRY_HAXELIB

static String GetFileContents(String inFile)
{
   char buf[2049];
#ifndef _WIN32
   FILE *file = fopen(inFile.__CStr(),"rb");
   if (!file)
   {
      // printf("Could not open %S\n", inFile.__s);
      return null();
   }

   int bytes = fread(buf,1,2048,file);
   fclose(file);
#else
   // Not the CRT's streams: a failing load reads these files, a thread can
   //  be loading while main returns, and exit frees the CRT's table of
   //  streams under it, so its fopen faulted (#371)
   HANDLE file = CreateFileW(inFile.__WCStr(), GENERIC_READ,
                             FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                             0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
   if (file==INVALID_HANDLE_VALUE)
      return null();

   int bytes = 0;
   DWORD got = 0;
   while(bytes<2048 && ReadFile(file, buf+bytes, 2048-bytes, &got, 0) && got>0)
      bytes += (int)got;
   CloseHandle(file);
#endif
   if (bytes<1)
      return null();
   buf[bytes]='\0';
   // Trim trailing whitespace - a hand-edited .current/.dev with a
   // trailing newline failed every later path probe with no diagnostic
   while(bytes>0 && (buf[bytes-1]=='\n' || buf[bytes-1]=='\r' ||
                     buf[bytes-1]==' ' || buf[bytes-1]=='\t'))
      buf[--bytes]='\0';
   if (bytes<1)
      return null();
   return String::create(buf);
}

static String GetEnv(const char *inPath)
{
   #ifdef _WIN32
   // The ANSI getenv mangles non-ASCII values (user-name home paths), and
   // the no-copy String constructor aliased CRT storage that a concurrent
   // putenv could free
   wchar_t wname[128];
   int n = 0;
   for(; inPath[n] && n<127; n++)
      wname[n] = inPath[n];
   wname[n] = 0;
   wchar_t wbuf[1024];
   DWORD len = GetEnvironmentVariableW(wname, wbuf, 1024);
   if (len==0 || len>=1024)
      return String();
   return String::create(wbuf, (int)len);
   #else
   const char *env  = getenv(inPath);
   if (!env)
      return String();
   return String::create(env);
   #endif
}

static String FindHaxelib(String inLib)
{
   bool loadDebug = getenv("HXCPP_LOAD_DEBUG");

   // printf("FindHaxelib %S\n", inLib.__s);

   String haxepath;
   hx::strbuf convertBuf;
   hx::strbuf convertBuf1;

   struct stat s;
   if ( (stat(".haxelib",&s)==0 && (s.st_mode & S_IFDIR) ) )
      haxepath = HX_CSTRING(".haxelib");
   if (loadDebug)
      printf( haxepath.length ? "Found local .haxelib\n" : "No local .haxelib\n");

   if (haxepath.length==0)
   {
      haxepath = GetEnv("HAXELIB_PATH");
      if (loadDebug)
         printf("HAXELIB_PATH env:%s\n", haxepath.out_str(&convertBuf));
   }

   if (haxepath.length==0)
   {
       #ifdef _WIN32
       String home = GetEnv("HOMEDRIVE") + GetEnv("HOMEPATH") + HX_CSTRING("/.haxelib");
       #else
       String home = GetEnv("HOME") + HX_CSTRING("/.haxelib");
       #endif
       haxepath = GetFileContents(home);
       if (loadDebug)
          printf("HAXEPATH home:%s\n", haxepath.out_str(&convertBuf));
   }

   if (haxepath.length==0)
   {
      haxepath = GetEnv("HAXEPATH");
      if (loadDebug)
         printf("HAXEPATH env:%s\n", haxepath.out_str(&convertBuf));
      if (haxepath.length>0)
      {
         haxepath += HX_CSTRING("/lib");
      }
   }

   if (loadDebug)
      printf("HAXEPATH dir:%s\n", haxepath.out_str(&convertBuf));

   if (haxepath.length==0)
   {
       haxepath = GetFileContents(HX_CSTRING("/etc/.haxepath"));
       if (loadDebug) printf("HAXEPATH etc:%s\n", haxepath.out_str(&convertBuf));
   }

   if (haxepath.length==0)
   {
      #ifdef _WIN32
      haxepath = HX_CSTRING("C:\\HaxeToolkit\\haxe\\lib");
      #else
      haxepath = HX_CSTRING("/usr/lib/haxe/lib");
      #endif
       if (loadDebug) printf("HAXEPATH default:%s\n", haxepath.out_str(&convertBuf));
   }

   String dir = haxepath + HX_CSTRING("/") + inLib + HX_CSTRING("/");


   String dev = dir + HX_CSTRING(".dev");
   String path = GetFileContents(dev);
   if (loadDebug) printf("Read dev location from file :%s, got %s\n", dev.out_str(&convertBuf), path.out_str(&convertBuf1));
   if (path.length==0)
   {
      path = GetFileContents(dir + HX_CSTRING(".current"));
      if (path.length==0)
         return null();
      // Replace "." with "," ...
      String with_commas;
      for(int i=0;i<path.length;i++)
         if (path.getChar(i)=='.')
            with_commas += HX_CSTRING(",");
         else
            with_commas += path.substr(i,1);

      path = dir + with_commas + HX_CSTRING("/");
   }

   return path;
}

#endif // HXCPP_TRY_HAXELIB


typedef std::map<std::string,void *> RegistrationMap;
RegistrationMap *sgRegisteredPrims=0;

// find(), not operator[] - every missed probe permanently inserted a null
// entry, growing the map and turning read-only lookups into mutations
static void *FindRegisteredPrim(const char *inName)
{
   if (!sgRegisteredPrims)
      return 0;
   RegistrationMap::iterator it = sgRegisteredPrims->find(inName);
   return it==sgRegisteredPrims->end() ? 0 : it->second;
}



static std::vector<String> &sgLibPath = *new std::vector<String>();

static bool sgLibPathIsInit = false;

String __hxcpp_get_bin_dir()
{
   return
#if defined(HX_WINRT)
  #ifdef HXCPP_ARM64
    HX_CSTRING("WinRTArm64");
  #elif defined(HXCPP_M64)
    HX_CSTRING("WinRT64");
  #else
    HX_CSTRING("WinRT");
  #endif
#elif defined(_WIN32)
  #ifdef HXCPP_ARM64
    HX_CSTRING("WindowsArm64");
  #elif defined(HXCPP_M64)
    HX_CSTRING("Windows64");
  #else
    HX_CSTRING("Windows");
  #endif
// Unix...
#elif defined(__APPLE__)
  #ifdef HXCPP_ARM64
    HX_CSTRING("MacArm64");
  #elif defined(HXCPP_M64)
    HX_CSTRING("Mac64");
  #else
    HX_CSTRING("Mac");
  #endif
#elif defined (ANDROID)
    HX_CSTRING("Android");
#elif defined(WEBOS)
    HX_CSTRING("webOS");
#elif defined(BLACKBERRY)
    HX_CSTRING("BlackBerry");
#elif defined(RASPBERRYPI)
    HX_CSTRING("RPi");
#elif defined(__EMSCRIPTEN__)
    HX_CSTRING("Emscripten");
#elif defined(TIZEN)
    HX_CSTRING("Tizen");
#elif defined(IPHONESIM)
    HX_CSTRING("IPhoneSim");
#elif defined(IPHONEOS)
    HX_CSTRING("IPhoneOs");
#elif defined(APPLETVSIM)
    HX_CSTRING("AppleTVSim");
#elif defined(APPLETVOS)
    HX_CSTRING("AppleTVOS");
#else
  #ifdef HXCPP_ARM64
    HX_CSTRING("LinuxArm64");
  #elif defined(HXCPP_ARMV7)
    HX_CSTRING("LinuxArm");
  #elif defined(HXCPP_M64)
    HX_CSTRING("Linux64");
  #else
    HX_CSTRING("Linux");
  #endif
#endif
}

String __hxcpp_get_dll_extension()
{
   return
#if defined(_WIN32) || defined(HX_WINRT)
    HX_CSTRING(".dll");
#elif defined(IPHONEOS)
    HX_CSTRING(".ios.dylib");
#elif defined(IPHONESIM)
    HX_CSTRING(".sim.dylib");
#elif defined(APPLETVOS)
    HX_CSTRING(".tvos.dylib");
#elif defined(APPLETVSIM)
    HX_CSTRING(".sim.dylib");
#elif defined(__APPLE__)
    HX_CSTRING(".dylib");
#elif defined(ANDROID) || defined(GPH) || defined(WEBOS) || defined(BLACKBERRY) || defined(__EMSCRIPTEN__) || defined(TIZEN)
    HX_CSTRING(".so");
#else
    HX_CSTRING(".dso");
#endif
}

void __hxcpp_push_dll_path(String inPath)
{
   // An empty path used to become "/" (the filesystem root) in the search
   // list, and a one-character path skipped the separator check
   if (inPath.length==0)
      return;
   LoaderLock lock;
   int lastCode = inPath.cca(inPath.length-1);

   if ( lastCode!='\\' && lastCode!='/')
      sgLibPath.push_back( (inPath + HX_CSTRING("/")).makePermanent() );
   else
      sgLibPath.push_back( inPath.makePermanent() );
}



#ifdef HXCPP_NO_DYNAMIC_LOADING

Dynamic __loadprim(String inLib, String inPrim,int inArgCount)
{
   String full_name = inPrim;
   switch(inArgCount)
   {
      case 0: full_name += HX_CSTRING("__0"); break;
      case 1: full_name += HX_CSTRING("__1"); break;
      case 2: full_name += HX_CSTRING("__2"); break;
      case 3: full_name += HX_CSTRING("__3"); break;
      case 4: full_name += HX_CSTRING("__4"); break;
      case 5: full_name += HX_CSTRING("__5"); break;
      default:
          full_name += HX_CSTRING("__MULT");
   }

   // Permanent before it becomes a map key: the map node is invisible to
   // the GC, and the old post-insert makePermanent only changed the local
   // copy, leaving the key's character data to be collected
   String libString = (inLib + HX_CSTRING("_") + full_name).makePermanent();
   LoaderLock lock;
   LoadedMap::iterator cached = sLoadedMap.find(libString);
   if (cached!=sLoadedMap.end() && cached->second)
      return Dynamic(cached->second);

   void *registered = FindRegisteredPrim(full_name.__CStr());
   // Try with lib name ...
   if (!registered)
      registered = FindRegisteredPrim(libString.__CStr());

   if (registered)
   {
      ExternalPrimitive *prim = new ExternalPrimitive(registered,inArgCount,libString);
      sLoadedMap[libString] = prim;
      return Dynamic(prim);
   }

   printf("Primitive not found : %s\n", full_name.__CStr() );
   return null();
}

void *__hxcpp_get_proc_address(String inLib, String inPrim,bool ,bool inQuietFail)
{
   void *registered = FindRegisteredPrim(inPrim.__CStr());
   if (registered)
      return registered;

   if (!inQuietFail)
      printf("Primitive not found : %s\n", inPrim.__CStr() );
   return 0;
}

int __hxcpp_unload_all_libraries() { return 0; }


#else


extern "C" void *hx_cffi(const char *inName);

// Why the last library the search found was refused, for the final message
static std::string &sgRefusedLoad = *new std::string();

// Loads a library the search found, refusing one that cannot run here.  A
// Neko VM library, such as Neko's own std.ndll or regexp.ndll, exports
// __neko_entry_point, whose entry needs a running Neko VM: calling it read
// through a null VM pointer, so cpp.Lib.load("std", ...) crashed wherever
// Neko's folder is on the search path (libhxcpp #518).  Every library built
// against hxcpp's CFFI exports hx_set_loader, so an entry point without one
// marks a library built for Neko.  It is unloaded before anything in it is
// called, and the search goes on
static Module LoadCandidate(const String &inPath)
{
   Module module = hxLoadLibrary(inPath);
   if (module && hxFindSymbol(module,"__neko_entry_point") && !hxFindSymbol(module,"hx_set_loader"))
   {
      std::string file = inPath.utf8_str();
      #if defined(_WIN32) && !defined(HX_WINRT)
      // A bare name was found somewhere on the search path: say where
      wchar_t wfile[MAX_PATH];
      DWORD len = GetModuleFileNameW(module, wfile, MAX_PATH);
      if (len>0 && len<MAX_PATH)
         file = String::create(wfile, (int)len).utf8_str();
      #endif
      hxFreeLibrary(module);
      sgRefusedLoad = file + " is a Neko VM library";
      if (gLoadDebug)
         printf("Refused %s\n", sgRefusedLoad.c_str());
      return 0;
   }
   return module;
}


void *__hxcpp_get_proc_address(String inLib, String full_name,bool inNdllProc,bool inQuietFail)
{
   LoaderLock lock;
   if (inLib.length==0)
   {
      void *registeredStatic = FindRegisteredPrim(full_name.__CStr());
      if (registeredStatic)
         return registeredStatic;
      if (!inQuietFail)
      {
         #ifdef ANDROID
         __android_log_print(ANDROID_LOG_ERROR, "loader", "Could not find primitive %s in static link", full_name.__CStr());
         #else
         fprintf(stderr,"Could not find primitive %s in static link.\n", full_name.__CStr());
         #endif
      }
      return nullptr;
   }

   String bin = __hxcpp_get_bin_dir();
   String deviceExt = __hxcpp_get_dll_extension();


   #ifdef HX_ANDROID
   String module_name = HX_CSTRING("lib") + inLib;
   #else
   String module_name = inLib;
   #endif

   #if defined(HX_WINRT) && defined(HXCPP_DEBUG)
   gLoadDebug = true;
   #elif defined(IPHONE) || defined(APPLETV)
   gLoadDebug = true;
   setenv("DYLD_PRINT_APIS","1",true);

   #elif !defined(HX_WINRT)
   gLoadDebug = gLoadDebug || getenv("HXCPP_LOAD_DEBUG");
   #endif

   if (!sgLibPathIsInit)
   {
      sgLibPathIsInit = true;
      #ifndef HX_WINRT 
      sgLibPath.push_back( HX_CSTRING("./") );
      #endif
      #ifdef HX_MACOS
      sgLibPath.push_back( HX_CSTRING("@executable_path/") );
      #endif
      sgLibPath.push_back( HX_CSTRING("") );

      #ifdef HXCPP_TRY_HAXELIB
      String hxcpp = GetEnv("HXCPP");
      if (hxcpp.length==0)
         hxcpp = FindHaxelib( HX_CSTRING("hxcpp") );
      if (hxcpp.length!=0)
         __hxcpp_push_dll_path(hxcpp+HX_CSTRING("/bin/") + bin + HX_CSTRING("/"));
      #endif
   }

   hx::strbuf convertBuf;


   LoadedModule::iterator modIt = sgLoadedModule.find(module_name.utf8_str());
   Module module = modIt==sgLoadedModule.end() ? 0 : modIt->second;

   bool new_module = module==0;

   if (!module)
   {
      void *registered = FindRegisteredPrim(full_name.__CStr());
      // Try with lib name ...
      if (!registered)
      {
         String libString = inLib + HX_CSTRING("_") + full_name;
         registered = FindRegisteredPrim(libString.__CStr());
      }

      if (registered)
         return registered;
   }

   if (!module && gLoadDebug)
   {
      #ifdef HX_WINRT
      WINRT_LOG("Searching for %s...\n", inLib.out_str(&convertBuf));
      #elif defined(ANDROID)
       __android_log_print(ANDROID_LOG_INFO, "loader", "Searching for %s...", module_name.out_str(&convertBuf));
      #else
      printf("Searching for %s...\n", inLib.out_str(&convertBuf));
      #endif
   }

   String haxelibPath;
   // Each search reports its own failures, not an earlier load's
   sgLastLoadError.clear();
   sgRefusedLoad.clear();

#ifdef HX_WINRT
   for(int e=0; module==0 && e<1; e++) //only accept DLL
#else
   for(int e=0; module==0 && e<3; e++)
#endif
   {
      String extension = e==0 ? deviceExt : e==1 ? HX_CSTRING(".ndll") : HX_CSTRING("");

      for(int path=0;path<sgLibPath.size();path++)
      {
         #ifdef HX_WINRT
         String testPath = module_name + extension;
         #else
         String testPath =  sgLibPath[path] +  module_name + extension;
         #endif
         if (gLoadDebug)
         {
            #ifdef HX_WINRT
            WINRT_LOG(" try %s...\n", testPath.out_str(&convertBuf));
            #elif !defined(ANDROID)
            printf(" try %s...\n", testPath.out_str(&convertBuf));
            #else
            __android_log_print(ANDROID_LOG_INFO, "loader", "Try %s", testPath.out_str(&convertBuf));
            #endif
         }
         module = LoadCandidate(testPath);
         if (module)
         {
            if (gLoadDebug)
            {
               #ifdef HX_WINRT
               WINRT_LOG("Found %s\n", testPath.out_str(&convertBuf));
               #elif !defined(ANDROID)
               printf("Found %s\n", testPath.out_str(&convertBuf));
               #else
               __android_log_print(ANDROID_LOG_INFO, "loader", "Found %s", testPath.out_str(&convertBuf));
               #endif
            }
            break;
         }
      }

      #ifdef HXCPP_TRY_HAXELIB
      if (!module)
      {
         if (e==0)
            haxelibPath = FindHaxelib(inLib);

         if (haxelibPath.length!=0)
         {
            String testPath  = haxelibPath + HX_CSTRING("/ndll/") + bin + HX_CSTRING("/") + inLib + extension;
            if (gLoadDebug)
               printf(" try %s...\n", testPath.out_str(&convertBuf));
            module = LoadCandidate(testPath);
            if (module && gLoadDebug)
            {
               printf("Found %s\n", testPath.out_str(&convertBuf));
            }


            #if defined(HX_MACOS) && defined(HXCPP_ARM64)
            if (!module)
            {
               // Fat binary?
               String testPath  = haxelibPath + HX_CSTRING("/ndll/Mac64/") + inLib + extension;
               if (gLoadDebug)
                  printf(" try %s...\n", testPath.out_str(&convertBuf));
               module = LoadCandidate(testPath);
               if (module && gLoadDebug)
               {
                  printf("Found %s\n", testPath.out_str(&convertBuf));
               }
            }
            #endif
         }
      }
      #endif
   }

   if (!module)
   {
      String message = HX_CSTRING("Could not load module ") + inLib + HX_CSTRING("@") + full_name;
      // The classic message gave no reason - a missing dependent library
      // or wrong bitness looked identical to file-not-found
      // A library that was found and refused says more than the failures
      // around it, such as a later path that had no file
      if (!sgRefusedLoad.empty())
         message = message + HX_CSTRING(" (") + String::create(sgRefusedLoad.c_str()) + HX_CSTRING(")");
      else if (!sgLastLoadError.empty())
         message = message + HX_CSTRING(" (") + String::create(sgLastLoadError.c_str()) + HX_CSTRING(")");
      hx::Throw(message);
   }


   if (new_module)
   {
      sgLoadedModule[module_name.utf8_str()] = module;

      sgOrderedModules.push_back(module);

      SetLoaderProcFunc set_loader = (SetLoaderProcFunc)hxFindSymbol(module,"hx_set_loader");
      if (set_loader)
         set_loader(hx_cffi);

      GetNekoEntryFunc func = (GetNekoEntryFunc)hxFindSymbol(module,"__neko_entry_point");
      if (func)
      {
         NekoEntryFunc entry = (NekoEntryFunc)func();
         if (entry)
            entry();
      }
   }

   FundFunc proc_query = (FundFunc)hxFindSymbol(module,full_name.__CStr());
   if (!proc_query)
       proc_query = (FundFunc)hxFindSymbol(module, (inLib + HX_CSTRING("_") + full_name).__CStr());

   // Quiet only drops the message: a missing symbol has no query function to call
   if (!proc_query)
   {
      if (!inQuietFail)
      {
         #ifdef ANDROID
         __android_log_print(ANDROID_LOG_ERROR, "loader", "Could not find primitive %s in %p",
           full_name.__CStr(), module);
         #else
         fprintf(stderr,"Could not find primitive %s.\n", full_name.__CStr());
         #endif
      }
      return 0;
   }

   if (!inNdllProc)
      return (void *)proc_query;

   void *proc = proc_query();
   if (!proc && !inQuietFail)
   {
      #ifdef ANDROID
      __android_log_print(ANDROID_LOG_ERROR, "loader", "Could not identify primitive %s in %s",
        full_name.__CStr(), inLib.__CStr() );
      #else
      fprintf(stderr,"Could not identify primitive %s in %s\n", full_name.__CStr(),inLib.__CStr());
      #endif
   }

   return proc;
}

int __hxcpp_unload_all_libraries()
{
   LoaderLock lock;
   int unloaded = 0;
   while(sgOrderedModules.size())
   {
      Module module = sgOrderedModules.back();
      sgOrderedModules.pop_back();
      hxFreeLibrary(module);
      unloaded++;
   }
   // A later load must not see freed module handles, and the cached
   // primitives point into the unmapped libraries - calling one would be
   // use-after-free.  Nulling the proc makes a call throw instead
   sgLoadedModule.clear();
   for(LoadedMap::iterator i=sLoadedMap.begin(); i!=sLoadedMap.end(); ++i)
      if (i->second)
         i->second->mProc = 0;
   sLoadedMap.clear();
   return unloaded;
}



Dynamic __loadprim(String inLib, String inPrim,int inArgCount)
{
   String full_name = inPrim;
   switch(inArgCount)
   {
      case 0: full_name += HX_CSTRING("__0"); break;
      case 1: full_name += HX_CSTRING("__1"); break;
      case 2: full_name += HX_CSTRING("__2"); break;
      case 3: full_name += HX_CSTRING("__3"); break;
      case 4: full_name += HX_CSTRING("__4"); break;
      case 5: full_name += HX_CSTRING("__5"); break;
      default:
          full_name += HX_CSTRING("__MULT");
   }

   // Permanent before it becomes a map key: the map node is invisible to
   // the GC, and the old post-insert makePermanent only changed the local
   // copy - every lookup after the next collection compared against freed
   // character data
   String primName = (inLib+HX_CSTRING("@")+full_name).makePermanent();
   LoaderLock lock;
   LoadedMap::iterator cached = sLoadedMap.find(primName);
   if (cached!=sLoadedMap.end() && cached->second)
      return Dynamic(cached->second);

   void *proc = __hxcpp_get_proc_address(inLib,full_name,true);
   if (proc)
   {
      ExternalPrimitive *saved = new ExternalPrimitive(proc,inArgCount,primName);
      sLoadedMap[primName] = saved;
      return Dynamic(saved);
   }
   return null();
}

#endif // not HXCPP_NO_DYNAMIC_LOADING

void __hxcpp_run_dll(String inLib, String inFunc)
{
   typedef void (*VoidVoid)();

   void *result = __hxcpp_get_proc_address(inLib,inFunc,false);
   if (result)
      ((VoidVoid)result)();
}

// This can be used to find symbols in static libraries

int __hxcpp_register_prim(const char *inName,void *inProc)
{
   // Plain lock: native libraries register from static initializers, which
   // can run before hxcpp has started, and nothing here allocates
   std::lock_guard<std::recursive_mutex> lock(LoaderMutex());
   if (sgRegisteredPrims==0)
      sgRegisteredPrims = new RegistrationMap();
   void * &proc = (*sgRegisteredPrims)[inName];
   if (proc)
   {
      printf("Warning : duplicate symbol %s\n", inName);
   }
   proc = inProc;
   return 0;
}

