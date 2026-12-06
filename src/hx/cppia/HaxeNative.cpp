#include <hxcpp.h>
#include <hx/Scriptable.h>
#include "Cppia.h"
#include <algorithm>
#include <mutex>


namespace hx
{


typedef std::map<std::string, HaxeNativeClass *> ScriptRegisteredMap;
static ScriptRegisteredMap *sScriptRegistered = 0;

typedef std::map<std::string, HaxeNativeInterface *> HaxeNativeIntefaceMap;
static HaxeNativeIntefaceMap *sScriptRegisteredInterface = 0;


// -- ScriptCallEntry ---

// Zero before any constructor runs, and the entries are static objects, so the list
//  is whole by the time main starts whatever order the files initialise in
static ScriptCallEntry *sScriptCallEntries = 0;

ScriptCallEntry::ScriptCallEntry(hx::Class *inClass, const char *inName, StackExecute inExecute, const char *inSignature, bool inIsStatic)
   : classRef(inClass), name(inName), execute(inExecute), signature(inSignature), isStatic(inIsStatic)
{
   next = sScriptCallEntries;
   sScriptCallEntries = this;
}

// A host has thousands of entries and a script can link as many calls, so the entries
//  are indexed by name when a script first asks for one. Modules load on any thread:
//  the lock is held for the lookup alone, and the collector's memory is not touched
//  under it, so a thread never waits for a collection while holding it.
typedef std::unordered_map<std::string, std::vector<ScriptCallEntry *> > ScriptCallIndex;
static ScriptCallIndex sScriptCallIndex;
static ScriptCallEntry *sScriptCallIndexed = 0;
static std::mutex sScriptCallLock;

static ScriptCallEntry *findScriptCallEntry(hx::Class_obj *inClass, const std::string &inName, bool inStatic)
{
   std::lock_guard<std::mutex> lock(sScriptCallLock);
   // A library loaded since registered more
   if (sScriptCallIndexed!=sScriptCallEntries)
   {
      sScriptCallIndex.clear();
      sScriptCallIndexed = sScriptCallEntries;
      for(ScriptCallEntry *e = sScriptCallIndexed; e; e = e->next)
         sScriptCallIndex[e->name].push_back(e);
   }

   ScriptCallIndex::iterator named = sScriptCallIndex.find(inName);
   if (named!=sScriptCallIndex.end())
   {
      // A class is compared through the entry's own reference to it, which is filled
      //  in when the class registers
      std::vector<ScriptCallEntry *> &entries = named->second;
      for(size_t i=0;i<entries.size();i++)
         if (entries[i]->isStatic==inStatic && entries[i]->classRef->mPtr==inClass)
            return entries[i];
   }
   return 0;
}

ScriptNamedFunction HaxeNativeClass::findScriptCall(hx::Class inClass, const String &inName, bool inStatic)
{
   std::string name = inName.utf8_str();
   // An entry is named as the function is in C++, where the Haxe compiler puts _hx_
   //  before a name C++ could not take. A script asks by the Haxe name.
   std::string remapped = "_hx_" + name;

   for(hx::Class_obj *cls = inClass.mPtr; cls; cls = cls->mSuper ? cls->mSuper->mPtr : 0)
   {
      ScriptCallEntry *entry = findScriptCallEntry(cls, name, inStatic);
      if (!entry)
         entry = findScriptCallEntry(cls, remapped, inStatic);
      if (entry)
         return ScriptNamedFunction(entry->name, entry->execute, entry->signature, entry->isStatic);

      if (inStatic)
         break;

      // A function it inherits from a class that does have script functions. Those
      //  call through the vtable, so a function the class overrides is still reached.
      HaxeNativeClass *registered = findClass(cls->mName.utf8_str());
      if (registered)
         return registered->findFunction(name);
   }
   return ScriptNamedFunction(0,0,0,0,0);
}


// The calls into the host that had no typed function to link to, for
//  __scriptable_cppia_calls_by_name
static std::set<std::string> sCallsByName;
static std::mutex sCallsByNameLock;

void HaxeNativeClass::callByName(const String &inClass, const String &inName)
{
   std::string call = std::string(inClass.utf8_str()) + "." + inName.utf8_str();
   std::lock_guard<std::mutex> lock(sCallsByNameLock);
   sCallsByName.insert(call);
}

std::vector<std::string> HaxeNativeClass::callsByName()
{
   std::lock_guard<std::mutex> lock(sCallsByNameLock);
   return std::vector<std::string>(sCallsByName.begin(), sCallsByName.end());
}






// -- HaxeNativeClass ---

HaxeNativeClass::HaxeNativeClass(const std::string &inName, int inDataOffset, ScriptNamedFunction *inFunctions, hx::ScriptableClassFactory inFactory, ScriptNamedFunction inConstruct)
{
   name = inName;
   mDataOffset = inDataOffset;
   functions = inFunctions;
   factory = inFactory;
   construct = inConstruct;
   haxeSuper = 0;
   methodEntries = 0;
}

#ifdef NATIVE_CLASS_OVERRIDES_MARKED
void HaxeNativeClass::addVtableEntries( std::vector<std::string> &outVtable)
{
   if (haxeSuper)
      haxeSuper->addVtableEntries(outVtable);

   if (functions)
      for(ScriptNamedFunction *func = functions; func->name; func++)
         if (!func->isStatic && !func->isOverride)
            outVtable.push_back( func->name );
}
#else
void HaxeNativeClass::addVtableEntries(std::vector<std::string>& outVtable) {
   std::unordered_set<std::string> methodsSet;
   addVtableEntries(outVtable, methodsSet);
}

void HaxeNativeClass::addVtableEntries( std::vector<std::string> &outVtable,  std::unordered_set<std::string>& outMethodsSet)
{
   if (haxeSuper)
      haxeSuper->addVtableEntries(outVtable, outMethodsSet);

   if (functions)
      for (ScriptNamedFunction* func = functions; func->name; func++)
         if (!func->isStatic && outMethodsSet.find(func->name) == outMethodsSet.end()) {
            outVtable.push_back(func->name);
            outMethodsSet.emplace(func->name);
         }
}
#endif

void HaxeNativeClass::dump()
{
   printf("HaxeNativeClass %s\n", name.c_str());

   if (functions)
      for(ScriptNamedFunction *f=functions;f->name;f++)
         printf("  %s func %s\n", f->isStatic ? "static" : "virtual", f->name );
   if (haxeSuper)
   {
      printf("super:\n");
      haxeSuper->dump();
   }
}

ScriptNamedFunction HaxeNativeClass::findFunction(const std::string &inName)
{
   if (functions)
      for(ScriptNamedFunction *f=functions;f->name;f++)
         if (inName == f->name && !f->isStatic)
            return *f;
   if (haxeSuper)
      return haxeSuper->findFunction(inName);

   return ScriptNamedFunction(0,0,0,0,0);
}


const ScriptMethodEntry *HaxeNativeClass::findMethodEntry(const std::string &inName, const char *inSignature)
{
   if (functions)
      for(ScriptNamedFunction *f=functions;f->name;f++)
         if (inName == f->name && !f->isStatic)
         {
            #ifdef HX_SCRIPT_METHOD_ENTRIES
            if (inSignature && !strcmp(f->signature,inSignature))
               for(ScriptMethodEntry *e=methodEntries;e;e=e->next)
                  if (inName==e->name && !strcmp(e->signature,inSignature))
                     return e;
            #endif
            return 0;
         }
   if (haxeSuper)
      return haxeSuper->findMethodEntry(inName, inSignature);
   return 0;
}


ScriptNamedFunction HaxeNativeClass::findStaticFunction(String inName)
{
   if (functions)
      for(ScriptNamedFunction *f=functions;f->name;f++)
         if ( !strcmp(inName.utf8_str(),f->name) && f->isStatic)
            return *f;

   return ScriptNamedFunction(0,0,0,0,0);
}



// The maps are filled as the host starts, and only read after, by any thread
//  loading or running a script: a lookup with operator[] inserted the names it
//  missed, under threads walking or searching the same map (libhxcpp #466)
HaxeNativeClass *HaxeNativeClass::findClass(const std::string &inName)
{
   if (!sScriptRegistered)
      return 0;
   ScriptRegisteredMap::iterator it = sScriptRegistered->find(inName);
   return it==sScriptRegistered->end() ? 0 : it->second;
}

HaxeNativeClass *HaxeNativeClass::hxObject()
{
   return findClass("hx.Object");
}

void HaxeNativeClass::link()
{
   // Each load links, and the super classes it sets are shared by every module.
   //  Linking allocates, so a thread that waits for another's link waits in a
   //  GC-free zone: outside one, a collection the linker reached waited for it
   static std::mutex linkLock;
   if (!linkLock.try_lock())
   {
      hx::AutoGCFreeZone zone;
      linkLock.lock();
   }
   std::lock_guard<std::mutex> lock(linkLock, std::adopt_lock);
   HaxeNativeClass *hxObj = hxObject();
   for(ScriptRegisteredMap::iterator i = sScriptRegistered->begin(); i!=sScriptRegistered->end();++i)
   {
      if (!i->second)
         continue;

      DBGLOG("== %s ==\n", i->first.c_str());
      if (i->second == hxObj)
      {
         DBGLOG(" super =0\n");
         continue;
      }
      hx::Class cls = hx::Class_obj::Resolve( String(i->first.c_str() ) );
      if (cls.mPtr)
      {
         hx::Class superClass = cls->GetSuper();
         if (superClass.mPtr)
         {
            HaxeNativeClass *superRef = findClass(superClass.mPtr->mName.utf8_str());
            if (superRef)
            {
               DBGLOG("registered %s\n",superClass.mPtr->mName.utf8_str());
               i->second->haxeSuper = superRef;
            }
         }
      }

      DBGLOG("haxe super = %p\n", i->second->haxeSuper);
      if (!i->second->haxeSuper)
      {
         DBGLOG("using hx.Object\n");
         i->second->haxeSuper = hxObj;
      }
   }

}


// What the host gives scripts to link against, as text: each registered class
// with its super class, functions and fields, and each interface with its
// functions. Lists are sorted, so the same host source always gives the same
// text. Field offsets are left out: they change with the word size, not with
// what a script can use.
static std::string hostExports()
{
   std::string out;
   if (sScriptRegistered)
      for(ScriptRegisteredMap::iterator i = sScriptRegistered->begin(); i!=sScriptRegistered->end();++i)
      {
         // Lookups of a missing name leave empty entries
         if (!i->second)
            continue;
         HaxeNativeClass *native = i->second;
         out += "class " + native->name;
         hx::Class cls = hx::Class_obj::Resolve( String(native->name.c_str()) );
         if (cls.mPtr && cls->GetSuper().mPtr)
            out += " extends " + std::string(cls->GetSuper()->mName.utf8_str());
         out += "\n";

         std::vector<std::string> members;
         if (native->construct.signature)
            members.push_back(std::string("new ") + native->construct.signature);
         if (native->functions)
            for(ScriptNamedFunction *f=native->functions;f->name;f++)
               members.push_back(std::string(f->isStatic ? "static function " : "function ") + f->name + " " + (f->signature ? f->signature : ""));
         if (cls.mPtr)
         {
            if (cls->mMemberStorageInfo)
               for(const hx::StorageInfo *s=cls->mMemberStorageInfo; s->name.raw_ptr(); s++)
                  members.push_back("var " + std::string(s->name.utf8_str()) + " " + std::to_string((int)s->type));
            if (cls->mStaticStorageInfo)
               for(const hx::StaticInfo *s=cls->mStaticStorageInfo; s->name.raw_ptr(); s++)
                  members.push_back("static var " + std::string(s->name.utf8_str()) + " " + std::to_string((int)s->type));
         }
         std::sort(members.begin(), members.end());
         for(size_t m=0;m<members.size();m++)
            out += "  " + members[m] + "\n";
      }

   if (sScriptRegisteredInterface)
      for(HaxeNativeIntefaceMap::iterator i = sScriptRegisteredInterface->begin(); i!=sScriptRegisteredInterface->end();++i)
      {
         if (!i->second)
            continue;
         out += "interface " + i->second->name + "\n";
         std::vector<std::string> members;
         if (i->second->functions)
            for(ScriptNamedFunction *f=i->second->functions;f->name;f++)
               members.push_back(std::string("function ") + f->name + " " + (f->signature ? f->signature : ""));
         std::sort(members.begin(), members.end());
         for(size_t m=0;m<members.size();m++)
            out += "  " + members[m] + "\n";
      }
   return out;
}

// A 64-bit FNV-1a hash of hostExports, as 16 hex digits. Worked out on first
// use, after every class has registered at boot
const std::string &HaxeNativeClass::hostFingerprint()
{
   static const std::string fingerprint = []()
   {
      std::string exports = hostExports();
      unsigned long long hash = 14695981039346656037ULL;
      for(size_t i=0;i<exports.size();i++)
      {
         hash ^= (unsigned char)exports[i];
         hash *= 1099511628211ULL;
      }
      char buf[17];
      snprintf(buf, sizeof(buf), "%016llx", hash);
      return std::string(buf);
   }();
   return fingerprint;
}


// -- HaxeNativeInterface ---


ScriptFunction HaxeNativeInterface::findFunction(const std::string &inName)
{
   if (functions)
      for(ScriptNamedFunction *f=functions;f->name;f++)
         if (inName == f->name)
            return *f;
   //if (haxeSuper)
   //   return haxeSuper->findFunction(inName);

   return ScriptFunction(0,0);
}



void ScriptableRegisterClass( String inName, int inDataOffset, ScriptNamedFunction *inFunctions, hx::ScriptableClassFactory inFactory, hx::ScriptFunction inConstruct)
{
   DBGLOG("ScriptableRegisterClass %s\n", inName.out_str());
   if (!sScriptRegistered)
      sScriptRegistered = new ScriptRegisteredMap();
   HaxeNativeClass *registered = new HaxeNativeClass(inName.utf8_str(),inDataOffset, inFunctions,inFactory, inConstruct);
   (*sScriptRegistered)[inName.utf8_str()] = registered;
   //printf("Registering %s -> %p\n",inName.out_str(),(*sScriptRegistered)[inName.utf8_str()]);
}


HaxeNativeInterface::HaxeNativeInterface(const std::string &inName,
                                         ScriptNamedFunction *inFunctions,
                                         void *inScriptTable )
{
   name = inName;
   functions = inFunctions;
   scriptTable = inScriptTable;
}

#ifdef HX_SCRIPT_METHOD_ENTRIES
void ScriptableRegisterMethodEntries(String inName, ScriptMethodEntry *inEntries)
{
   if (!sScriptRegistered)
      return;
   ScriptRegisteredMap::iterator it = sScriptRegistered->find(inName.utf8_str());
   if (it!=sScriptRegistered->end())
      it->second->methodEntries = inEntries;
}

void ScriptEntryThrew(hx::Object *inValue)
{
   CppiaCtx::getCurrent()->exception = hx::toPendingException(inValue);
}

void ScriptEntryThrewText(const char *inText)
{
   CppiaCtx::getCurrent()->exception = Dynamic(String(inText)).mPtr;
}
#endif


void ScriptableRegisterInterface( String inName,
                                  ScriptNamedFunction *inFunctions,
                                  void *inScriptTable)
{
   DBGLOG("ScriptableInterfaceFactory %s\n",inName.out_str());
   if (!sScriptRegisteredInterface)
      sScriptRegisteredInterface = new HaxeNativeIntefaceMap();

   HaxeNativeInterface *registered = new HaxeNativeInterface(inName.utf8_str(), inFunctions, inScriptTable);
   (*sScriptRegisteredInterface)[inName.utf8_str()] = registered;
}


HaxeNativeInterface *HaxeNativeInterface::findInterface(const std::string &inName)
{
   if (!sScriptRegisteredInterface)
      return 0;
   HaxeNativeIntefaceMap::iterator it = sScriptRegisteredInterface->find(inName);
   return it==sScriptRegisteredInterface->end() ? 0 : it->second;
}




} // end namespace hx
