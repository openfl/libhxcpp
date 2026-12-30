   #include <hxcpp.h>
#include "Cppia.h"
#include "CppiaStream.h"
#include <algorithm>
#include <atomic>
#include <mutex>

namespace hx
{


static int sTypeSize[] = { 0, 0, sizeof(hx::Object *), sizeof(String), sizeof(Float), sizeof(int) };

#ifdef CPPIA_JIT
// The moves of a function that captures nothing, which one not linked has too
static const ScriptCallable::JitCaptureMove sNoCaptureMoves[] = { { -1, 0 }, { -1, 0 } };
#endif

// --- ScriptCallable ----------------------------------------------------

String sInvalidArgCount = HX_CSTRING("Invalid arguement count");







ScriptCallable::ScriptCallable(CppiaStream &stream)
{
   body = 0;
   stackSize = 0;
   data = 0;
   returnTypeId = stream.getTypeId();
   returnType = etVoid;
   isBoolReturn = false;
   argCount = stream.checkCount(stream.getInt());
   args.resize(argCount);
   hasDefault.resize(argCount);
   initVals.resize(argCount);
   captureSize = 0;
   callSigArgs = 0;
   callSigFull = 0;
   typedCallMatch = -1;
   hasDefaults = false;
   staticEntry = false;
   // Until CppiaFunction::load finds it is the body of a class's function
   isLocal = true;
   #ifdef CPPIA_JIT
   compiled = 0;
   ownsCompiled = false;
   lazy = false;
   jitCaptureMoveList = sNoCaptureMoves;
   runEntries.store(0, std::memory_order_relaxed);
   #endif
   for(int a=0;a<argCount;a++)
   {
      args[a].fromStream(stream);
      bool init = stream.getBool();
      hasDefault[a] = init;
      if (init)
         initVals[a].fromStream(stream);
   }
   body = createCppiaExpr(stream);
}


ScriptCallable::ScriptCallable(CppiaExpr *inBody) : CppiaDynamicExpr(inBody)
{
   returnTypeId = 0;
   returnType = etVoid;
   isBoolReturn = false;
   argCount = 0;
   stackSize = 0;
   captureSize = 0;
   callSigArgs = 0;
   callSigFull = 0;
   typedCallMatch = -1;
   hasDefaults = false;
   body = inBody;
   data = 0;
   staticEntry = false;
   isLocal = false;
   #ifdef CPPIA_JIT
   compiled = 0;
   ownsCompiled = false;
   lazy = false;
   jitCaptureMoveList = sNoCaptureMoves;
   runEntries.store(0, std::memory_order_relaxed);
   #endif
}


class RelayExpr : public CppiaExpr
{
   StackExecute execute;
   public:
      RelayExpr( StackExecute inExecute )
      {
         execute = inExecute;
      }

   void runVoid(CppiaCtx *ctx) HXCPP_OVERRIDE
   {
      execute(ctx);
   }
};

ScriptCallable::ScriptCallable(CppiaModule &inModule,ScriptNamedFunction *inFunction)
{
   returnTypeId = 0;
   returnType = etVoid;
   isBoolReturn = false;

   argCount = 0;
   stackSize = 0;
   captureSize = 0;
   callSigArgs = 0;
   callSigFull = 0;
   typedCallMatch = -1;
   hasDefaults = false;
   //body = inBody;
   data = 0;

   const char *signature = inFunction->signature;
   int argCount = strlen(signature)-1;
   if (argCount<0)
      throw "ScriptNamedFunction: Invalid arg count";

   args.resize(argCount);
   hasDefault.resize(argCount);
   initVals.resize(argCount);
   for(int i=0;i<args.size();i++)
   {
      CppiaStackVar &arg = args[i];
      arg.nameId = 0;
      switch(signature[i+1])
      {
         case sigBool:
         case sigInt:
            arg.argType = etInt;
            arg.storeType = fsInt;
            break;
         case sigFloat:
            arg.argType = etFloat;
            arg.storeType = fsFloat;
            break;
         case sigString:
            arg.argType = etString;
            hasDefault[i] = true;
            arg.storeType = fsString;
            break;
         case sigObject:
            arg.argType = etObject;
            hasDefault[i] = true;
            arg.storeType = fsObject;
            break;
         default:
            throw "Bad haxe signature";
      }
   }
   body = new RelayExpr(inFunction->execute);
   staticEntry = false;
   isLocal = false;

   #ifdef CPPIA_JIT
   // magically already compiled for us
   compiled = inFunction->execute;
   ownsCompiled = false;
   lazy = false;
   jitCaptureMoveList = sNoCaptureMoves;
   runEntries.store(0, std::memory_order_relaxed);
   #endif
}


ScriptCallable::~ScriptCallable()
{
   #ifdef CPPIA_JIT
   if (compiled && ownsCompiled)
      CppiaCompiler::freeCompiled(compiled);
   RunEntry *entry = runEntries.load(std::memory_order_relaxed);
   while(entry)
   {
      RunEntry *next = entry->next;
      if (entry->entry)
         CppiaCompiler::freeCompiled((CppiaFunc)entry->entry);
      delete entry;
      entry = next;
   }
   #endif
}

// Call signatures are interned once for every module, which may link on any thread
int internCallSignature(const std::string &inSignature)
{
   static std::mutex &lock = *new std::mutex();
   static std::map<std::string,int> &ids = *new std::map<std::string,int>();
   std::lock_guard<std::mutex> hold(lock);
   std::map<std::string,int>::iterator it = ids.find(inSignature);
   if (it!=ids.end())
      return it->second;
   int id = (int)ids.size() + 1;
   ids[inSignature] = id;
   return id;
}

// A Bool comes back as an Int, which a call wanting an Int takes as it is
char callReturnCode(ExprType inType)
{
   switch(inType)
   {
      case etInt: return 'i';
      case etFloat: return 'f';
      case etString: return 's';
      case etObject: return 'o';
      default: return 'v';
   }
}

CppiaExpr *ScriptCallable::link(CppiaModule &inModule)
{
   StackLayout *oldLayout = inModule.layout;
   StackLayout layout(oldLayout);
   inModule.layout = &layout;
   data = &inModule;
   // A local function belongs to no class, so the JIT finds it here
   inModule.functions.push_back(this);

   // A module's main, which names no type, uses the first, which a malformed
   //  module may not have
   if (returnTypeId<0 || returnTypeId>=(int)inModule.types.size())
      throw "Bad type id";
   returnType = inModule.types[ returnTypeId ]->expressionType;
   isBoolReturn = inModule.types[ returnTypeId ]->haxeClass==ClassOf<bool>();
   layout.returnType = returnType;
   layout.returnArray = inModule.types[ returnTypeId ]->arrayType;

   arrayArgs.clear();
   for(int a=0;a<args.size();a++)
   {
      args[a].link(inModule, hasDefault[a]);
      if (args[a].type->arrayType!=arrNotArray)
         arrayArgs.push_back(&args[a]);
   }

   for(int a=0;a<initVals.size();a++)
      if (hasDefault[a])
      {
         args[a].linkDefault();
         hasDefaults = true;
      }

   body = body->link(inModule);

   captureVars.swap(layout.captureVars);
   captureSize = layout.captureSize;
   captureCopies.clear();
   for(int i=0;i<captureVars.size();i++)
   {
      CppiaStackVar *var = captureVars[i];
      CaptureCopy copy = { var->stackPos, var->capturePos, var->fromStackPos, sTypeSize[var->expressionType] };
      captureCopies.push_back(copy);
   }

   #ifdef CPPIA_JIT
   // Every size is a whole number of 4 bytes, so a capture's words, and on 64
   //  bits the 4 bytes some have past them, move all of it
   jitCaptureMoves.clear();
   for(int part=0;part<2;part++)
   {
      for(int i=0;i<captureCopies.size();i++)
      {
         const CaptureCopy &copy = captureCopies[i];
         int words = copy.size - copy.size % (int)sizeof(void *);
         int from = part==0 ? 0 : words;
         int to = part==0 ? words : copy.size;
         int step = part==0 ? (int)sizeof(void *) : (int)sizeof(int);
         for(int at=from; at<to; at+=step)
         {
            JitCaptureMove move = { copy.stackPos + at, copy.capturePos + at };
            jitCaptureMoves.push_back(move);
         }
      }
      JitCaptureMove end = { -1, 0 };
      jitCaptureMoves.push_back(end);
   }
   jitCaptureMoveList = jitCaptureMoves.data();

   // The debugger reads and writes every local in the frame
   jitLocals.clear();
   #if !defined(HXCPP_DEBUGGER) && !defined(HXCPP_STACK_SCRIPTABLE)
   for(std::map<int,CppiaStackVar *>::iterator i=layout.varMap.begin();i!=layout.varMap.end();++i)
   {
      CppiaStackVar *var = i->second;
      // findVar leaves an empty entry for each variable it looked for outside
      if (!var || var->capture || var->closureCaptured)
         continue;
      if (!args.empty() && var>=&args[0] && var<=&args.back())
         continue;
      bool isInt = var->expressionType==etInt && var->storeType==fsInt;
      bool isFloat = var->expressionType==etFloat && var->storeType==fsFloat;
      #ifdef HXCPP_ALIGN_FLOAT
      isFloat = false;
      #endif
      if (isInt || isFloat)
      {
         JitLocal local = { var->stackPos, var->expressionType };
         jitLocals.push_back(local);
      }
   }
   #endif
   #endif

   #ifdef HXCPP_STACK_SCRIPTABLE
   std::swap(varMap,layout.varMap);
   position.scriptCallable = this;
   #endif

   stackSize = layout.size;
   inModule.layout = oldLayout;

   // A call passes an object as it is only where no array conversion is wanted
   std::string signature = "(";
   for(int a=0;a<args.size();a++)
      switch(args[a].argType)
      {
         case etInt: signature += 'i'; break;
         case etFloat: signature += 'f'; break;
         case etString: signature += 's'; break;
         default: signature += args[a].type && args[a].type->arrayType!=arrNotArray ? 'a' : 'o';
      }
   signature += ")";
   callSigArgs = internCallSignature(signature);
   callSigFull = internCallSignature(signature + callReturnCode(returnType));

   // An array argument takes an object converted, which a typed call does not give
   typedCallMatch = -1;
   if (args.size()<=hx::typedCallMaxArgs)
   {
      typedCallMatch = (int)args.size();
      for(int a=0;a<args.size();a++)
      {
         int kind = 7;
         switch(args[a].argType)
         {
            case etInt: kind = hx::typedCallInt; break;
            case etFloat: kind = hx::typedCallFloat; break;
            case etString: kind = hx::typedCallString; break;
            default:
               if (!args[a].type || args[a].type->arrayType==arrNotArray)
                  kind = hx::typedCallObject;
         }
         typedCallMatch |= kind << (4 + 3*a);
      }
   }

   position.className = className;
   position.functionName = functionName;
   position.fileName = filename;
   position.fullName = filename;
   #ifdef HXCPP_STACK_LINE
   // A breakpoint on the function by name stops where the line hook first
   // runs in it, the first statement of its body
   position.firstLineNumber = body ? body->firstLine() : line;
   #endif

   #ifdef HXCPP_DEBUGGER
   position.fileHash = Hash(0,filename);
   int hash = Hash(0,className);
   hash = Hash(hash,".");
   position.classFuncHash = Hash(hash,functionName);
   #endif

   #ifdef CPPIA_JIT
   //printf("Compile?\n");
   #endif

   return this;
}

#ifdef HXCPP_STACK_SCRIPTABLE

// The base holds this, then the arguments and locals at their stackPos. A
// frame's scriptStack is base + stackSize in jitted code; the interpreter
// pushes this and the arguments, then allocates the whole layout again before it
static unsigned char *scriptableBase(unsigned char *inStack, int stackSize,
                                     const std::vector<CppiaStackVar> &args, bool inCompiled)
{
   if (inCompiled)
      return inStack - stackSize;
   int argBytes = 0;
   for (int i = 0; i < (int)args.size(); i++)
      argBytes += sTypeSize[args[i].argType];
   return inStack - stackSize - sizeof(hx::Object *) - argBytes;
}

// Without the JIT, as on Emscripten, every frame is interpreted
static bool isJitted(const ScriptCallable *inFunc)
{
   #ifdef CPPIA_JIT
   return inFunc->getCompiled()!=0;
   #else
   return false;
   #endif
}

void ScriptCallable::getScriptableVariables(unsigned char *inStack, Array<Dynamic> outNames)
{
   unsigned char *base = scriptableBase(inStack, stackSize, args, isJitted(this));

   hx::Object *thizz = CppiaCtx::getSlot<hx::Object *>(base);
   if (thizz && !staticEntry)
      outNames->push(HX_CSTRING("this"));

   for(CppiaStackVarMap::iterator i=varMap.begin();i!=varMap.end();++i)
   {
      CppiaStackVar *var = i->second;
      outNames->push(var->module->strings[ var->nameId] );
   }
}


bool ScriptCallable::getScriptableValue(unsigned char *inStack, String inName, ::Dynamic &outValue)
{
   unsigned char *base = scriptableBase(inStack, stackSize, args, isJitted(this));
   if (inName == HX_CSTRING("this") && !staticEntry)
   {
      outValue = CppiaCtx::getSlot<hx::Object *>(base);
      return true;
   }


   for(CppiaStackVarMap::iterator i=varMap.begin();i!=varMap.end();++i)
   {
      CppiaStackVar *var = i->second;
      if ( var->module->strings[ var->nameId]==inName)
      {
         outValue = var->getInFrame(base);
         return true;
      }
   }

   return false;
}


bool ScriptCallable::setScriptableValue(unsigned char *inStack, String inName, ::Dynamic inValue)
{
   unsigned char *base = scriptableBase(inStack, stackSize, args, isJitted(this));
   for(CppiaStackVarMap::iterator i=varMap.begin();i!=varMap.end();++i)
   {
      CppiaStackVar *var = i->second;
      if ( var->module->strings[ var->nameId]==inName)
      {
         var->setInFrame(base,inValue);
         return true;
      }
   }

   return false;
}


#endif


int ScriptCallable::Hash(int value, const char *inString)
{
   if (inString)
      while(*inString)
         value = value*223 + *inString++;
   return value;
}


#ifdef CPPIA_JIT





void ScriptCallable::genArgs(CppiaCompiler *compiler, CppiaExpr *inThis, Expressions &inArgs, const JitVal &inThisVal)
{
   int inCount = inArgs.size();
   bool badCount = argCount<inCount;

   for(int i=inCount;i<argCount && !badCount;i++)
      if (!hasDefault[i])
         badCount = true;

   if (badCount)
   {
      printf("Arg count mismatch %d!=%d ?\n", argCount, (int)inArgs.size());
      printf(" %s at %s:%d %s\n", getName(), filename, line, functionName);
      CPPIA_CHECK(0);
      throw Dynamic(HX_CSTRING("Arg count error"));
      //return;
   }


   int framePos = compiler->getCurrentFrameSize();
   // Push this ...
   if (inThis)
   {
      inThis->genCode(compiler, JitFramePos(framePos), etObject);
   }
   else if (inThisVal.valid())
   {
      compiler->move( JitFramePos(framePos), inThisVal );
   }
   else
   {
      compiler->move( JitFramePos(framePos), JitVal( (void *)0 ));
   }
   compiler->addFrame(etObject);


   for(int a=0;a<argCount;a++)
   {
      CppiaStackVar &var = args[a];
      if (a>=inCount)
      {
         int framePos = compiler->getCurrentFrameSize();
         switch(var.argType)
         {
            case etInt:
               compiler->move( JitFramePos(framePos).as(jtInt), 0 );
               break;
            case etObject:
               compiler->move( JitFramePos(framePos).as(jtPointer), (void *)0 );
               break;
            case etFloat:
               compiler->move( JitFramePos(framePos).as(jtInt), 0 );
               compiler->move( JitFramePos(framePos).as(jtInt) + 4, 0 );
               break;
            case etString:
               compiler->move( JitFramePos(framePos).as(jtInt), 0 );
               compiler->move( JitFramePos(framePos).as(jtPointer) + StringOffset::Ptr, (void *)0 );
               break;
            default: ;
         }
         // The unconditional addFrame below covers this slot - advancing
         // here as well pushed every subsequent omitted optional arg one
         // slot past where the callee reads it
      }
      else
      {
         int framePos = compiler->getCurrentFrameSize();
         inArgs[a]->genCode(compiler, JitFramePos(framePos).as( getJitType(var.argType) ), var.argType);
      }
      compiler->addFrame(var.argType);
   }
}


void ScriptCallable::genModuleAnchor(CppiaCompiler *compiler)
{
   if (staticEntry && data)
   {
      compiler->move( sJitTemp0, JitVal( (void *)&data->owner ) );
      compiler->move( sJitTemp0, sJitTemp0.star(jtPointer,0) );
      compiler->move( sJitFrame.star(jtPointer,0), sJitTemp0 );
   }
}

#ifdef HXCPP_DEBUGGER
static void SLJIT_FUNC zeroLocals(unsigned char *inLocals, void *inSize)
{
   memset(inLocals, 0, (size_t)inSize);
}

// The interpreter zeroes a frame's locals; jitted code writes each before
// reading it, but the debugger can read any of them at any time. A closure's
// captured variables are copied into its frame before its code runs, so only
// the locals around them are cleared
void ScriptCallable::genZeroLocals(CppiaCompiler *compiler)
{
   int argEnd = sizeof(void *);
   for(int i=0;i<args.size();i++)
      argEnd += sTypeSize[args[i].argType];

   std::vector< std::pair<int,int> > captured;
   for(int i=0;i<captureVars.size();i++)
   {
      CppiaStackVar *var = captureVars[i];
      captured.push_back( std::make_pair(var->stackPos, var->stackPos + sTypeSize[var->expressionType]) );
   }
   std::sort(captured.begin(), captured.end());

   int from = argEnd;
   for(int i=0;i<=(int)captured.size();i++)
   {
      int to = i<(int)captured.size() ? captured[i].first : stackSize;
      if (to > from)
      {
         compiler->add(sJitArg1.as(jtPointer), sJitFrame.as(jtPointer), from );
         compiler->callNative( (void *)zeroLocals, sJitArg1.as(jtPointer), JitVal((void *)(size_t)(to - from)) );
      }
      if (i<(int)captured.size() && captured[i].second > from)
         from = captured[i].second;
   }
}
#endif

void ScriptCallable::genDefaults(CppiaCompiler *compiler)
{
   if (hasDefaults)
   {
      for(int i=0;i<args.size();i++)
         if (hasDefault[i])
            args[i].genDefault(compiler, initVals[i]);
   }
}


#endif


void ScriptCallable::pushArgs(CppiaCtx *ctx, hx::Object *inThis, Expressions &inArgs)
{
   BCR_VCHECK;
   int inCount = inArgs.size();
   bool badCount = argCount<inCount;

   for(int i=inCount;i<argCount && !badCount;i++)
      if (!hasDefault[i])
         badCount = true;

   if (badCount)
   {
      printf("Arg count mismatch %d!=%d ?\n", argCount, (int)inArgs.size());
      printf(" %s at %s:%d %s\n", getName(), filename, line, functionName);
      CPPIA_CHECK(0);
      throw Dynamic(HX_CSTRING("Arg count error"));
      //return;
   }


   ctx->push( inThis );

   for(int a=0;a<argCount;a++)
   {
      CppiaStackVar &var = args[a];
      if (a>=inCount)
      {
         pushDefault(ctx,a);
      }
      else
      {
         switch(var.argType)
         {
            case etInt:
               ctx->pushInt(inArgs[a]->runInt(ctx));
               break;
            case etFloat:
               ctx->pushFloat(inArgs[a]->runFloat(ctx));
               break;
            case etString:
               ctx->pushString(inArgs[a]->runString(ctx));
               break;
            default:
               ctx->pushObject(inArgs[a]->runObject(ctx));
         }
         BCR_VCHECK;
      }
   }
}



void ScriptCallable::pushArgsDynamic(CppiaCtx *ctx, hx::Object *inThis, Array<Dynamic> &inArgs)
{
   BCR_VCHECK;

   int inCount = inArgs==null() ? 0 : inArgs->length;

   ctx->push( inThis );

   for(int a=0;a<argCount;a++)
   {
      CppiaStackVar &var = args[a];

      if (a<inCount && (inArgs[a].mPtr || !hasDefault[a]))
      {
         switch(var.argType)
         {
            case etInt:
               ctx->pushInt(inArgs[a]);
               break;
            case etFloat:
               ctx->pushFloat(inArgs[a]);
               break;
            case etString:
               ctx->pushString(inArgs[a]);
               break;
            default:
               ctx->pushObject(inArgs[a].mPtr);
         }
         BCR_VCHECK;
      }
      else
      {
         pushDefault(ctx,a);
      }
   }
}


// Return the closure
hx::Object *ScriptCallable::runObject(CppiaCtx *ctx)
{
   return createClosure(ctx,this);
}

const char *ScriptCallable::getName() { return "ScriptCallable"; }
String ScriptCallable::runString(CppiaCtx *ctx) { return HX_CSTRING("#function"); }

void ScriptCallable::runVoid(CppiaCtx *ctx)
{
}


#ifdef CPPIA_JIT
struct AutoFrame
{
   StackContext *ctx;
   unsigned char *frame;

   AutoFrame(StackContext *inCtx) : ctx(inCtx)
   {
      frame = ctx->frame;
   }
   ~AutoFrame()
   {
      ctx->frame = frame;
   }
};
#endif



// Throws what compiled code left in ctx->exception. A throw in compiled code, and
//  one a helper of it caught, set the exception stack, and each compiled function
//  the exception has left added its call as it returned. So it goes on as a
//  rethrow: hx::Throw would empty the stack here, and what catches the exception
//  outside the script would find none of the script's calls. One that set no
//  stack, as a C++ exception that is not Haxe's, starts it here
static void throwPendingException(CppiaCtx *ctx)
{
   Dynamic caught = fromPendingException(ctx->exception);
   ctx->exception = nullptr;
   #ifdef HXCPP_STACK_TRACE
   if (ctx->mIsUnwindingException)
      HX_STACK_DO_RETHROW(caught);
   #endif
   HX_STACK_DO_THROW(caught);
}

void ScriptCallable::convertArrayArgs(CppiaCtx *ctx)
{
   for(size_t i=0;i<arrayArgs.size();i++)
   {
      unsigned char *slot = ctx->frame + arrayArgs[i]->stackPos;
      hx::Object *given = CppiaCtx::getSlot<hx::Object *>(slot);
      hx::Object *array = toArrayKind(given, arrayArgs[i]->type->arrayType);
      if (array!=given)
         CppiaCtx::setSlot(slot, array);
   }
}

// Run the actual function
void ScriptCallable::runFunction(CppiaCtx *ctx)
{

   #ifdef CPPIA_JIT
   CppiaFunc code = getCompiled();
   if (lazy && !code)
   {
      compileLazy();
      code = getCompiled();
   }
   if (code)
   {
      {
      AutoFrame frame(ctx);
      //printf("Running compiled code...\n");
      code(ctx);
      //printf("Done.\n");
      }
      if (ctx->exception)
         throwPendingException(ctx);
   }
   else
   #endif
   {
      if (stackSize)
      {
         // Unchecked, deep script recursion otherwise memsets straight
         // past the script stack
         if (ctx->pointer + stackSize > ctx->stackEnd && !ctx->growScriptStack(stackSize))
            hx::Throw( HX_CSTRING("Stack Overflow") );
         memset(ctx->pointer, 0 , stackSize );
         ctx->pointer += stackSize;
      }

      if (hasDefaults)
      {
         for(int i=0;i<args.size();i++)
            if (hasDefault[i])
               args[i].setDefault(ctx, initVals[i]);
      }
      if (staticEntry && data)
         CppiaCtx::setSlot(ctx->frame, data->owner);

      CPPIA_STACK_FRAME(this);
      CPPIA_STACK_LINE(this);
      convertArrayArgs(ctx);
      body->runVoid(ctx);
   }
}



// Run the actual function - like runFunction, but stack may already contain values
void ScriptCallable::runFunctionClosure(CppiaCtx *ctx)
{
   #ifdef CPPIA_JIT
   CppiaFunc code = getCompiled();
   if (lazy && !code)
   {
      compileLazy();
      code = getCompiled();
   }
   if (code)
   {
      {
      AutoFrame frame(ctx);
      //printf("Running compiled code...\n");
      code(ctx);
      //printf("Done.\n");
      }
      if (ctx->exception)
         throwPendingException(ctx);
   }
   else
   #endif
   {
      if (hasDefaults)
      {
         for(int i=0;i<args.size();i++)
            if (hasDefault[i])
               args[i].setDefault(ctx, initVals[i]);
      }
      if (staticEntry && data)
         CppiaCtx::setSlot(ctx->frame, data->owner);

      CPPIA_STACK_FRAME(this);
      CPPIA_STACK_LINE(this);
      convertArrayArgs(ctx);
      body->runVoid(ctx);
   }
}


void ScriptCallable::addStackVarsSpace(CppiaCtx *ctx)
{
   if (stackSize)
   {
      if (ctx->pointer + stackSize > ctx->stackEnd && !ctx->growScriptStack(stackSize))
         hx::Throw( HX_CSTRING("Stack Overflow") );
      memset(ctx->pointer, 0 , stackSize );
      ctx->pointer += stackSize;
   }
}


#ifdef CPPIA_JIT
void ScriptCallable::genCode(CppiaCompiler *compiler,const JitVal &inDest,ExprType destType)
{
   compiler->move(sJitCtxFrame, sJitFrame);
   compiler->callNative( (void *)createClosure, sJitCtx, (void *)this );
   compiler->convertReturnReg(etObject, inDest, destType);
}
#endif


bool ScriptCallable::pushDefault(CppiaCtx *ctx,int arg)
{
   switch(args[arg].argType)
   {
      case etInt:
         ctx->pushInt(0);
         break;
      case etFloat:
         ctx->pushFloat(0);
         break;
      case etString:
         ctx->pushString( String() );
         break;
      default:
         ctx->pushObject(null());
   }
   return true;
}

void ScriptCallable::addExtraDefaults(CppiaCtx *ctx,int inHave)
{
   if (inHave>argCount)
      return;

   for(int a=inHave;a<argCount;a++)
      pushDefault(ctx,a);
}


#ifdef CPPIA_JIT

#ifdef HXCPP_STACK_TRACE
static void SLJIT_FUNC pushFrame(StackContext *inCtx, StackFrame *inFrame )
{
   inCtx->pushFrame(inFrame);
}

static void SLJIT_FUNC popFrame(StackContext *inCtx, StackFrame *inFrame)
{
   inCtx->popFrame(inFrame);
}

// The StackFrame is a native local at this offset, as the script stack only
// keeps 4-byte alignment
static void onReturn( CppiaCompiler *inCompiler, int frameLocal )
{
   inCompiler->add(sJitArg1.as(jtPointer), JitLocalPos(frameLocal).getReg().as(jtPointer), frameLocal );
   inCompiler->callNative( (void *)popFrame, sJitCtx.as(jtPointer), sJitArg1.as(jtPointer));
}

void ScriptCallable::genPushFrame(CppiaCompiler *compiler, int frameLocal)
{
   compiler->move(JitLocalPos(frameLocal + offsetof(StackFrame,position)), (void *)&position );
      #if defined(HXCPP_STACK_LINE) && defined(HXCPP_DEBUGGER)
      // As the StackFrame constructor does - the debugger walks these lists
      compiler->move(JitLocalPos(frameLocal + offsetof(StackFrame,variables)), (void *)0 );
      compiler->move(JitLocalPos(frameLocal + offsetof(StackFrame,catchables)), (void *)0 );
      #endif
      #ifdef HXCPP_STACK_SCRIPTABLE
      compiler->add(sJitArg1.as(jtPointer), sJitFrame.as(jtPointer), stackSize );
      compiler->move(JitLocalPos(frameLocal + offsetof(StackFrame,scriptStack)), sJitArg1.as(jtPointer) );
      #endif
   compiler->add(sJitArg1.as(jtPointer), JitLocalPos(frameLocal).getReg().as(jtPointer), frameLocal );
   compiler->callNative( (void *)pushFrame, sJitCtx.as(jtPointer), sJitArg1.as(jtPointer) );
}
#endif


// One pass over the function: a measure, the first of which also counts the
//  uses of each local, or with inMeasure false after beginGeneration, the code
void ScriptCallable::genPass(CppiaCompiler *compiler, bool inMeasure)
{
   #ifdef HXCPP_STACK_TRACE
   int frameLocal = compiler->allocTempSize(sizeof(StackFrame));
   #endif
   #ifdef HXCPP_DEBUGGER
   genZeroLocals(compiler);
   #endif
   genDefaults(compiler);
   genModuleAnchor(compiler);

   #ifdef HXCPP_STACK_TRACE
   genPushFrame(compiler, frameLocal);
   if (inMeasure)
   {
      compiler->setOnReturn( onReturn, frameLocal );
      #ifdef HXCPP_STACK_LINE
      compiler->setLineOffset( frameLocal + offsetof(StackFrame,lineNumber) );
      #endif
   }
   #endif

   for(size_t i=0;i<arrayArgs.size();i++)
      genToArrayKind(compiler, JitFramePos(arrayArgs[i]->stackPos,jtPointer), arrayArgs[i]->type->arrayType);

   body->genCode(compiler);

   #ifdef HXCPP_STACK_TRACE
   if (inMeasure)
      compiler->freeTempSize(sizeof(StackFrame));
   #endif
}

CppiaFunc ScriptCallable::generate(const JitRunEntryPlan *inEntry)
{
   CppiaCompiler *compiler = CppiaCompiler::create(stackSize);
   if (inEntry)
      compiler->setRunEntry(inEntry);
   for(size_t i=0;i<jitLocals.size();i++)
      compiler->declareLocal(jitLocals[i].stackPos, getJitType(jitLocals[i].type));

   // The first pass measures the code and counts the uses of each local.
   //  When the most used get registers, a second pass measures the code
   //  with them in registers
   genPass(compiler, true);
   if (compiler->chooseLocalRegisters())
      genPass(compiler, true);

   compiler->beginGeneration();

   // The last pass does the job
   genPass(compiler, false);

   CppiaFunc code = compiler->finishGeneration();
   delete compiler;
   return code;
}

void ScriptCallable::compile()
{
   if (!compiled && body)
   {
      CppiaFunc code = generate(0);
      // Another thread can find the code through compiled as soon as it is set
      ownsCompiled = true;
      setCompiled(code);
   }
}

// One function compiles at a time, and a thread that waits for another's to finish
// lets the collector run meanwhile, as compiling can allocate
static std::mutex &sLazyCompileLock = *new std::mutex();

void ScriptCallable::compileLazy()
{
   hx::EnterGCFreeZone();
   sLazyCompileLock.lock();
   hx::ExitGCFreeZone();
   std::lock_guard<std::mutex> hold(sLazyCompileLock, std::adopt_lock);
   if (!compiled)
      compile();
}

void CppiaFunction::markLazy()
{
   ScriptCallable *callable = dynamic_cast<ScriptCallable *>((CppiaExpr *)funExpr);
   if (callable)
      callable->lazy = true;
}
#endif

// --- CppiaClosure ----



// A call tells a script closure from another function object by its first word,
//  without a dynamic_cast: every CppiaClosure has the vtable in hx::gScriptClosureVTable,
//  which is set before main, below

// What the typed call from host code keeps out of line, or puts in line, so the
//  path a callback takes stays short
#if defined(_MSC_VER)
  #define CPPIA_INLINE __forceinline
  #define CPPIA_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
  #define CPPIA_INLINE inline __attribute__((always_inline))
  #define CPPIA_NOINLINE __attribute__((noinline))
#else
  #define CPPIA_INLINE inline
  #define CPPIA_NOINLINE
#endif

// One captured variable, of a size sTypeSize gives. Captures and frame slots can
//  sit at any multiple of 4, so it copies bytes, but by a size the compiler knows
//  where it can, which takes a move or two instead of a call
static inline void copyCaptured(unsigned char *outTo, const unsigned char *inFrom, int inSize)
{
   switch(inSize)
   {
      case 4: memcpy(outTo, inFrom, 4); return;
      case 8: memcpy(outTo, inFrom, 8); return;
      case 16: memcpy(outTo, inFrom, 16); return;
      default: memcpy(outTo, inFrom, inSize);
   }
}

class CppiaClosure : public hx::Object
{
public:
   inline void *operator new( size_t inSize, int inExtraDataSize )
     { return hx::InternalNew(inSize + inExtraDataSize,true); }
   inline void operator delete(void *,int) {}

   ScriptCallable *function;

   CppiaClosure(CppiaCtx *ctx, ScriptCallable *inFunction)
   {
      function = inFunction;

      unsigned char *base = ((unsigned char *)this) + sizeof(CppiaClosure);

      *(hx::Object **)base = ctx->getThis(false);

      const unsigned char *frame = ctx->frame;
      const ScriptCallable::CaptureCopy *copy = function->captureCopies.data();
      const ScriptCallable::CaptureCopy *end = copy + function->captureCopies.size();
      for(; copy<end; copy++)
         copyCaptured(base + copy->capturePos, frame + copy->fromStackPos, copy->size);
   }

   hx::Object **getThis() const
   {
      unsigned char *base = ((unsigned char *)this) + sizeof(CppiaClosure);
      return (hx::Object **)base;
   }

   // Create member closure...
   CppiaClosure(hx::Object *inThis, ScriptCallable *inFunction)
   {
      function = inFunction;
      *getThis() = inThis;
   }

   // Only for reading the vtable from: it has no function, nor room for this
   CppiaClosure() : function(0) { }


   // Writes this and the captured variables into the frame at inFrame
   CPPIA_INLINE void enterFrame(unsigned char *inFrame)
   {
      const unsigned char *base = ((unsigned char *)this) + sizeof(CppiaClosure);
      CppiaCtx::setSlot(inFrame, *(hx::Object * const *)base);

      const ScriptCallable::CaptureCopy *copy = function->captureCopies.data();
      const ScriptCallable::CaptureCopy *end = copy + function->captureCopies.size();
      for(; copy<end; copy++)
         copyCaptured(inFrame + copy->stackPos, base + copy->capturePos, copy->size);
   }

   // Runs the function in the frame at ctx->frame, which holds a slot for this and
   //  the first inHaveArgs arguments, with ctx->pointer past them, and leaves its result
   //  at ctx->frame. An exception from compiled code is thrown, or with !inThrow left in
   //  ctx->exception
   void runInFrame(CppiaCtx *ctx, int inHaveArgs, bool inThrow)
   {
      function->addExtraDefaults(ctx,inHaveArgs);
      function->addStackVarsSpace(ctx);
      enterFrame(ctx->frame);

      #ifdef CPPIA_JIT
      CppiaFunc code = function->getCompiled();
      if (function->lazy && !code)
      {
         function->compileLazy();
         code = function->getCompiled();
      }
      if (code)
      {
         {
         AutoFrame frame(ctx);
         code(ctx);
         }
         if (ctx->exception && inThrow)
            throwPendingException(ctx);
         return;
      }
      #endif

      function->runFunctionClosure(ctx);
      ctx->breakContReturn = 0;
   }

   // The result runInFrame left, boxed
   static CPPIA_INLINE hx::Object *boxResult(CppiaCtx *ctx, ScriptCallable *inFunction)
   {
      switch(inFunction->returnType)
      {
         case etFloat:
            return Dynamic(ctx->getFloat()).mPtr;
         case etInt:
            if (inFunction->isBoolReturn)
               return Dynamic((bool)ctx->getInt()).mPtr;
            return Dynamic(ctx->getInt()).mPtr;
         case etString:
            return Dynamic(ctx->getString()).mPtr;
         case etObject:
            return ctx->getObjectPtr();
         default: ;
      }
      return 0;
   }

   Dynamic doRun(CppiaCtx *ctx, int inHaveArgs)
   {
      runInFrame(ctx, inHaveArgs, true);
      return boxResult(ctx, function);
   }

   void pushArgDynamic(CppiaCtx *ctx, int a, Dynamic inValue)
   {
      // Developer has used dynamic to call a closure with wrong # parameters
      if (a>=function->args.size())
         return;

      if (!inValue.mPtr)
      {
         function->pushDefault(ctx,a);
         return;
      }

      switch(function->args[a].argType)
      {
         case etInt:
            ctx->pushInt(inValue->__ToInt());
            return;
         case etFloat:
            ctx->pushFloat(inValue->__ToDouble());
            break;
         case etString:
            ctx->pushString(inValue.mPtr ? inValue->toString() : String());
            break;
         default:
            {
               hx::Object *value = inValue.mPtr;
               if (value)
               {
                  ArrayType want = function->args[a].type->arrayType;
                  if (want!=arrNotArray)
                     value = DynamicToArrayType(value, want);
               }
               ctx->pushObject(value);
            }
      }
   }



   // An argument of a typed call that the function does not take as its own type:
   //  an Int, Float or Bool goes in as it is where the function takes it as that, as
   //  does a String the function takes as a String, and anything else goes in as
   //  pushArgDynamic has the Dynamic that __run would have been given, so the frame
   //  holds the same values
   void pushTypedArg(CppiaCtx *ctx, int a, int inKind, const hx::TypedCallArg &inArg)
   {
      if (a>=function->args.size())
         return;

      ExprType type = function->args[a].argType;
      switch(inKind)
      {
         case hx::typedCallInt:
            if (type==etInt)
               ctx->pushInt(inArg.intValue);
            else if (type==etFloat)
               ctx->pushFloat(inArg.intValue);
            else
               pushArgDynamic(ctx,a,Dynamic(inArg.intValue));
            return;
         case hx::typedCallBool:
            if (type==etInt)
               ctx->pushInt(inArg.boolValue);
            else
               pushArgDynamic(ctx,a,Dynamic(inArg.boolValue));
            return;
         case hx::typedCallFloat:
            if (type==etFloat)
               ctx->pushFloat(inArg.floatValue);
            else
               pushArgDynamic(ctx,a,Dynamic(inArg.floatValue));
            return;
         case hx::typedCallString:
            if (type==etString)
               ctx->pushString(*inArg.stringValue);
            else
               pushArgDynamic(ctx,a,Dynamic(*inArg.stringValue));
            return;
         default:
            pushArgDynamic(ctx,a,Dynamic(inArg.objectValue));
      }
   }

   // The result of a typed call, which wants inKind: as the function left it where
   //  that is the kind wanted, and otherwise boxed as __run returns it and converted
   //  as hx::callFunction converts that
   CPPIA_INLINE void writeTypedResult(CppiaCtx *ctx, int inKind, void *outResult)
   {
      ExprType type = function->returnType;
      switch(inKind)
      {
         case hx::typedCallVoid:
            return;
         case hx::typedCallInt:
            // A Bool is boxed as one, which gives 1 for any value but 0
            if (type==etInt)
               *(int *)outResult = function->isBoolReturn ? (ctx->getInt()!=0) : ctx->getInt();
            else
               *(int *)outResult = hx::TypedCallResultOf<int>::convert(boxResult(ctx,function));
            return;
         case hx::typedCallBool:
            if (type==etInt)
               *(bool *)outResult = ctx->getInt()!=0;
            else
               *(bool *)outResult = hx::TypedCallResultOf<bool>::convert(boxResult(ctx,function));
            return;
         case hx::typedCallFloat:
            if (type==etFloat)
               *(double *)outResult = ctx->getFloat();
            else
               *(double *)outResult = hx::TypedCallResultOf<double>::convert(boxResult(ctx,function));
            return;
         case hx::typedCallString:
            if (type==etString)
               *(String *)outResult = ctx->getString();
            else
               *(String *)outResult = hx::TypedCallResultOf<String>::convert(boxResult(ctx,function));
            return;
         default:
            *(hx::Object **)outResult = boxResult(ctx,function);
      }
   }

   // A call from host code through hx::callFunction (hx/TypedCall.h). When the
   //  function takes exactly these arguments and is compiled, it runs as jitted code
   //  calling a closure directly runs it: the arguments into a new frame as they are,
   //  the captured variables after them, and its code called. That is all this does,
   //  with the captures copied and the result written in line, since a host calls
   //  back this way once for every event or element; anything else goes to
   //  typedCallGeneral. The usual call, of a function that has an entry for these
   //  kinds, goes straight to the entry and needs nothing else, so it is kept apart
   //  from the rest, which makes it save no registers and keep no frame of its own
   static void typedCall(hx::Object *inClosure, int inMatch, int inKinds, const hx::TypedCallArg *inArgs, void *outResult)
   {
      #ifdef CPPIA_JIT
      // An entry exists only for a compiled function, and the first is the one made
      //  first, which a host calling back one closure keeps using
      ScriptCallable *function = ((CppiaClosure *)inClosure)->function;
      if (function->typedCallMatch==inMatch)
      {
         ScriptCallable::RunEntry *first = function->runEntries.load(std::memory_order_acquire);
         if (first && first->kinds==inKinds && first->entry)
         {
            int made = first->entry(CppiaCtx::getCurrent(), inClosure, inArgs, outResult);
            if (made!=0)
               typedCallNotMade(made, inClosure, inKinds, inArgs, outResult);
            return;
         }
      }
      #endif
      typedCallOther(inClosure, inMatch, inKinds, inArgs, outResult);
   }

   // An entry that did not make the call: one that threw, or found the stack too
   //  deep, which the general way grows
   static CPPIA_NOINLINE void typedCallNotMade(int inMade, hx::Object *inClosure, int inKinds, const hx::TypedCallArg *inArgs, void *outResult)
   {
      if (inMade==2)
         throwPending(CppiaCtx::getCurrent());
      typedCallGeneral((CppiaClosure *)inClosure, inKinds, inArgs, outResult);
   }

   static CPPIA_NOINLINE void typedCallOther(hx::Object *inClosure, int inMatch, int inKinds, const hx::TypedCallArg *inArgs, void *outResult)
   {
      CppiaClosure *closure = (CppiaClosure *)inClosure;

      #ifdef CPPIA_JIT
      ScriptCallable *function = closure->function;
      CppiaFunc code;
      if (function->typedCallMatch==inMatch && (code = function->getCompiled())!=0)
      {
         CppiaCtx *ctx = CppiaCtx::getCurrent();
         // The whole call in compiled code, where it has an entry: one that did
         //  not make it, as on a stack too deep, leaves it to the general way
         hx::ScriptClosureRunEntry entry = function->getRunEntry(inKinds);
         if (entry)
         {
            int made = entry(ctx, inClosure, inArgs, outResult);
            if (made==0)
               return;
            if (made==2)
               throwPending(ctx);
            typedCallGeneral(closure, inKinds, inArgs, outResult);
            return;
         }
         unsigned char *frame = ctx->pointer;
         if (frame + function->stackSize <= ctx->stackEnd)
         {
            AutoStack aut(ctx);
            // The slot for this, which enterFrame fills
            ctx->pointer += sizeof(hx::Object *);
            int count = inKinds & 15;
            for(int a=0; a<count; a++)
            {
               const hx::TypedCallArg &arg = inArgs[a];
               switch( (inKinds>>(4+3*a)) & 7 )
               {
                  case hx::typedCallInt: ctx->pushInt(arg.intValue); break;
                  case hx::typedCallBool: ctx->pushInt(arg.boolValue); break;
                  case hx::typedCallFloat: ctx->pushFloat(arg.floatValue); break;
                  case hx::typedCallString: ctx->pushString(*arg.stringValue); break;
                  default: ctx->pushObject(arg.objectValue);
               }
            }
            closure->enterFrame(frame);
            code(ctx);
            ctx->frame = frame;
            if (ctx->exception)
               throwPending(ctx);
            closure->writeTypedResult(ctx, (inKinds>>28) & 7, outResult);
            return;
         }
      }
      #endif

      typedCallGeneral(closure, inKinds, inArgs, outResult);
   }

   // Any other typed call: each argument goes in as pushTypedArg has it, and the
   //  function runs as __run runs it
   static CPPIA_NOINLINE void typedCallGeneral(CppiaClosure *closure, int inKinds, const hx::TypedCallArg *inArgs, void *outResult)
   {
      CppiaCtx *ctx = CppiaCtx::getCurrent();
      AutoStack aut(ctx);
      int count = inKinds & 15;
      ctx->pointer += sizeof(hx::Object *);
      for(int a=0; a<count; a++)
         closure->pushTypedArg(ctx, a, (inKinds>>(4+3*a)) & 7, inArgs[a]);
      closure->runInFrame(ctx, count, true);
      closure->writeTypedResult(ctx, (inKinds>>28) & 7, outResult);
   }

   // Throws what compiled code left in ctx->exception
   static CPPIA_NOINLINE void throwPending(CppiaCtx *ctx)
   {
      throwPendingException(ctx);
   }

   // A run of typed calls (hx::TypedCallRun): what typedCall checks for its compiled
   //  path, checked once, compiling a function the JIT left to its first call. The
   //  state is the context, where its pointer and frame are, and the compiled code
   static bool runBegin(hx::Object *inClosure, int inMatch, int inKinds, void **ioState)
   {
      #ifdef CPPIA_JIT
      ScriptCallable *function = ((CppiaClosure *)inClosure)->function;
      if (function->typedCallMatch!=inMatch)
         return false;
      CppiaFunc code = function->getCompiled();
      if (!code && function->lazy)
      {
         function->compileLazy();
         code = function->getCompiled();
      }
      if (!code)
         return false;
      CppiaCtx *ctx = CppiaCtx::getCurrent();
      if (ctx->pointer + function->stackSize > ctx->stackEnd)
         return false;
      ioState[0] = ctx;
      ioState[1] = (void *)code;
      ioState[2] = (void *)(size_t)(unsigned int)inKinds;
      ioState[hx::typedCallRunEntry] = (void *)function->getRunEntry(inKinds);
      return true;
      #else
      return false;
      #endif
   }

   // One call of a run: typedCall's compiled path, with its checks made. The frame
   //  starts where the context's pointer is now, as each call's does, and the
   //  context is as it was again before the call returns or throws. A run with an
   //  entry comes here when the entry did not make the call, or left an exception
   static void runCall(void *const *inState, hx::Object *inClosure, const hx::TypedCallArg *inArgs, void *outResult)
   {
      #ifdef CPPIA_JIT
      CppiaClosure *closure = (CppiaClosure *)inClosure;
      CppiaCtx *ctx = (CppiaCtx *)inState[0];
      if (ctx->exception)
         throwPending(ctx);
      int kinds = (int)(size_t)inState[2];
      unsigned char *pointer = ctx->pointer;
      unsigned char *frame = ctx->frame;
      if (pointer + closure->function->stackSize > ctx->stackEnd)
      {
         // Deeper than when the run began, as a call from inside the closure is
         typedCall(inClosure, closure->function->typedCallMatch, kinds, inArgs, outResult);
         return;
      }
      ctx->frame = pointer;
      ctx->pointer = pointer + sizeof(hx::Object *);
      int count = kinds & 15;
      for(int a=0; a<count; a++)
      {
         const hx::TypedCallArg &arg = inArgs[a];
         switch( (kinds>>(4+3*a)) & 7 )
         {
            case hx::typedCallInt: ctx->pushInt(arg.intValue); break;
            case hx::typedCallBool: ctx->pushInt(arg.boolValue); break;
            case hx::typedCallFloat: ctx->pushFloat(arg.floatValue); break;
            case hx::typedCallString: ctx->pushString(*arg.stringValue); break;
            default: ctx->pushObject(arg.objectValue);
         }
      }
      closure->enterFrame(pointer);
      ((CppiaFunc)inState[1])(ctx);
      ctx->frame = pointer;
      if (ctx->exception)
      {
         ctx->pointer = pointer;
         ctx->frame = frame;
         throwPending(ctx);
      }
      closure->writeTypedResult(ctx, (kinds>>28) & 7, outResult);
      ctx->pointer = pointer;
      ctx->frame = frame;
      #endif
   }

   // For hx::scriptClosureResultKind: what the function returns, when it takes
   //  exactly the arguments of inMatch
   static int typedResult(hx::Object *inClosure, int inMatch)
   {
      ScriptCallable *function = ((CppiaClosure *)inClosure)->function;
      if (function->typedCallMatch!=inMatch)
         return -1;
      switch(function->returnType)
      {
         case etInt: return function->isBoolReturn ? hx::typedCallBool : hx::typedCallInt;
         case etFloat: return hx::typedCallFloat;
         case etString: return hx::typedCallString;
         case etObject: return hx::typedCallObject;
         default: return hx::typedCallVoid;
      }
   }

   Dynamic __Run(const Array<Dynamic> &inArgs) HXCPP_OVERRIDE
   {
      CppiaCtx *ctx = CppiaCtx::getCurrent();

      AutoStack a(ctx);
      ctx->pointer += sizeof(hx::Object *);

      int haveArgs = !inArgs.mPtr ? 0 : inArgs->length;
      if (haveArgs>function->argCount)
         hx::Throw(sInvalidArgCount);

      for(int a=0; a<haveArgs; a++)
         pushArgDynamic(ctx,a,inArgs[a]);

      return doRun(ctx,haveArgs);
   }

#if (HXCPP_API_LEVEL<500)
   Dynamic __run() HXCPP_OVERRIDE
   {
      CppiaCtx *ctx = CppiaCtx::getCurrent();
      AutoStack a(ctx);
      ctx->pointer += sizeof(hx::Object *);
      return doRun(ctx,0);
   }

   Dynamic __run(D a) HXCPP_OVERRIDE
   {
      CppiaCtx *ctx = CppiaCtx::getCurrent();
      AutoStack aut(ctx);
      ctx->pointer += sizeof(hx::Object *);
      pushArgDynamic(ctx,0,a);
      return doRun(ctx,1);
   }
   Dynamic __run(D a,D b) HXCPP_OVERRIDE
   {
      CppiaCtx *ctx = CppiaCtx::getCurrent();
      AutoStack aut(ctx);
      ctx->pointer += sizeof(hx::Object *);
      pushArgDynamic(ctx,0,a);
      pushArgDynamic(ctx,1,b);
      return doRun(ctx,2);
   }
   Dynamic __run(D a,D b,D c) HXCPP_OVERRIDE
   {
      CppiaCtx *ctx = CppiaCtx::getCurrent();
      AutoStack aut(ctx);
      ctx->pointer += sizeof(hx::Object *);
      pushArgDynamic(ctx,0,a);
      pushArgDynamic(ctx,1,b);
      pushArgDynamic(ctx,2,c);
      return doRun(ctx,3);
   }
   Dynamic __run(D a,D b,D c,D d) HXCPP_OVERRIDE
   {
      CppiaCtx *ctx = CppiaCtx::getCurrent();
      AutoStack aut(ctx);
      ctx->pointer += sizeof(hx::Object *);
      pushArgDynamic(ctx,0,a);
      pushArgDynamic(ctx,1,b);
      pushArgDynamic(ctx,2,c);
      pushArgDynamic(ctx,3,d);
      return doRun(ctx,4);

   }
   Dynamic __run(D a,D b,D c,D d,D e) HXCPP_OVERRIDE
   {
      CppiaCtx *ctx = CppiaCtx::getCurrent();
      AutoStack aut(ctx);
      ctx->pointer += sizeof(hx::Object *);
      pushArgDynamic(ctx,0,a);
      pushArgDynamic(ctx,1,b);
      pushArgDynamic(ctx,2,c);
      pushArgDynamic(ctx,3,d);
      pushArgDynamic(ctx,4,e);
      return doRun(ctx,5);
   }
#endif

   void __Mark(hx::MarkContext *__inCtx) HXCPP_OVERRIDE
   {
      HX_MARK_MEMBER(*getThis());
      if (function->data)
         HX_MARK_OBJECT(function->data->owner);
      char *base = ((char *)this) + sizeof(CppiaClosure);
      for(int i=0;i<function->captureVars.size();i++)
         function->captureVars[i]->markClosure(base,__inCtx);
   }
#ifdef HXCPP_VISIT_ALLOCS
   void __Visit(hx::VisitContext *__inCtx) HXCPP_OVERRIDE
   {
      HX_VISIT_MEMBER(*getThis());
      char *base = ((char *)this) + sizeof(CppiaClosure);
      for(int i=0;i<function->captureVars.size();i++)
         function->captureVars[i]->visitClosure(base,__inCtx);
   }
#endif
   void *__GetHandle() const HXCPP_OVERRIDE { return *getThis(); }

   // As compiled code compares them: a method taken as a value is equal to the
   //  same method of the same object, each time one is made, and a local function
   //  to itself alone. One place in the source makes a new local function each time
   //  it runs, which can have captured other values, so its function and its this
   //  do not tell two apart
   int __Compare(const hx::Object *inRHS) const HXCPP_OVERRIDE
   {
      if (inRHS==this)
         return 0;
      const CppiaClosure *other = dynamic_cast<const CppiaClosure *>(inRHS);
      if (!other || function->isLocal)
         return -1;
      return (function==other->function && *getThis()==*other->getThis())? 0 : -1;
   }



   int __GetType() const HXCPP_OVERRIDE { return vtFunction; }
   int __ArgCount() const HXCPP_OVERRIDE { return function->args.size(); }

   String toString() HXCPP_OVERRIDE { return HX_CSTRING("function"); }
};

// Before main, as the inline calls in hx/TypedCall.h read these without a lock
static struct PublishScriptClosure
{
   PublishScriptClosure()
   {
      CppiaClosure probe;
      hx::gScriptClosureVTable = *(void **)&probe;
      hx::gScriptClosureTypedCall = CppiaClosure::typedCall;
      hx::gScriptClosureTypedResult = CppiaClosure::typedResult;
      hx::gScriptClosureRunBegin = CppiaClosure::runBegin;
      hx::gScriptClosureRunCall = CppiaClosure::runCall;
      #ifdef CPPIA_JIT
      // A run entry starts as hx::ScriptRunEntryHead, which header code reads
      static_assert(offsetof(ScriptCallable::RunEntry, kinds)==offsetof(hx::ScriptRunEntryHead, kinds) &&
                    offsetof(ScriptCallable::RunEntry, entry)==offsetof(hx::ScriptRunEntryHead, entry),
                    "RunEntry must start as ScriptRunEntryHead");
      hx::gScriptClosureFunctionOffset = (int)((char *)&probe.function - (char *)&probe);
      hx::gScriptFunctionMatchOffset = (int)offsetof(ScriptCallable, typedCallMatch);
      hx::gScriptFunctionEntriesOffset = (int)offsetof(ScriptCallable, runEntries);
      hx::gScriptClosureEntryNotMade = CppiaClosure::typedCallNotMade;
      #endif
   }
} sPublishScriptClosure;

hx::Object * CPPIA_CALL createClosure(CppiaCtx *ctx, ScriptCallable *inFunction)
{
   return new (inFunction->captureSize) CppiaClosure(ctx,inFunction);
}

hx::Object *createMemberClosure(hx::Object *inThis, ScriptCallable *inFunction)
{
   return new (sizeof(hx::Object *)) CppiaClosure(inThis,inFunction);
}

// The script function a bound method, or a closure with an object or captured
// variables, runs; 0 for any other object. A static function used as a value
// is left out: the module keeps one of those for each, so it says nothing about
// what else holds the module
ScriptCallable *getClosureFunction(hx::Object *inObj)
{
   CppiaClosure *closure = dynamic_cast<CppiaClosure *>(inObj);
   // The captured area always holds this, so a closure with nothing else in it
   // and a null this is a static function
   if (!closure || (!*closure->getThis() && closure->function->captureSize <= (int)sizeof(hx::Object *)))
      return 0;
   return closure->function;
}

ScriptCallable *scriptClosureTarget(hx::Object *inFunction)
{
   if (!inFunction || *(void **)inFunction!=hx::gScriptClosureVTable)
      return 0;
   return ((CppiaClosure *)inFunction)->function;
}

void runScriptClosure(CppiaCtx *ctx, hx::Object *inClosure, int inArgCount, bool inThrow)
{
   ((CppiaClosure *)inClosure)->runInFrame(ctx, inArgCount, inThrow);
}

hx::Object *boxScriptClosureResult(CppiaCtx *ctx, ScriptCallable *inFunction)
{
   return CppiaClosure::boxResult(ctx, inFunction);
}

#ifdef CPPIA_JIT
// The result a function's compiled code left at inResult, boxed as __run boxes it.
//  In line, as each jitted closure call whose result is wanted as a Dynamic boxes it
static CPPIA_INLINE hx::Object *boxFrameResult(ScriptCallable *function, const unsigned char *inResult)
{
   switch(function->returnType)
   {
      case etObject:
         return CppiaCtx::getSlot<hx::Object *>(inResult);
      case etInt:
         {
         int value = CppiaCtx::getSlot<int>(inResult);
         return function->isBoolReturn ? Dynamic(value!=0).mPtr : Dynamic(value).mPtr;
         }
      case etFloat:
         return Dynamic(CppiaCtx::getSlot<Float>(inResult)).mPtr;
      case etString:
         return Dynamic(CppiaCtx::getSlot<String>(inResult)).mPtr;
      default: ;
   }
   return 0;
}

// The result a closure's compiled code left at ioResult, boxed there as __run
//  boxes it, for a call that wants an object. A closure that threw left no
//  result, only what was in the slot before, which a String box would read as
//  a String: the caller's check of the exception comes after this
static void SLJIT_FUNC boxDirectResult(CppiaCtx *ctx, hx::Object *inClosure, unsigned char *ioResult)
{
   if (ctx->exception)
      return;
   ScriptCallable *function = ((CppiaClosure *)inClosure)->function;
   if (function->returnType!=etObject)
      CppiaCtx::setSlot(ioResult, boxFrameResult(function, ioResult));
}

// The same for a run entry, which gives the box to a typed call that wants an object
static hx::Object *SLJIT_FUNC boxRunEntryResult(ScriptCallable *inFunction, unsigned char *inResult)
{
   return boxFrameResult(inFunction, inResult);
}

hx::ScriptClosureRunEntry ScriptCallable::makeRunEntry(int inKinds)
{
   typedef JitRunEntryPlan Plan;
   CppiaFunc code = getCompiled();
   if (!code)
      return 0;

   hx::EnterGCFreeZone();
   sLazyCompileLock.lock();
   hx::ExitGCFreeZone();
   std::lock_guard<std::mutex> hold(sLazyCompileLock, std::adopt_lock);

   int count = 0;
   for(RunEntry *e = runEntries.load(std::memory_order_acquire); e; e=e->next, count++)
      if (e->kinds==inKinds)
         return e->entry;
   if (count>=maxRunEntries)
      return 0;

   // What typedCall does, from where it pushes the arguments to how
   //  writeTypedResult gives the result. A result it converts some other way
   //  has no entry, and typedCall makes those calls
   Plan plan;
   plan.code = code;
   plan.stackSize = stackSize;
   int pos = (int)sizeof(hx::Object *);
   int argCount = inKinds & 15;
   for(int a=0; a<argCount; a++)
   {
      int kind = (inKinds>>(4+3*a)) & 7;
      plan.argKinds.push_back(kind);
      plan.argPos.push_back(pos);
      switch(kind)
      {
         case hx::typedCallInt:
         case hx::typedCallBool:
            pos += (int)sizeof(int);
            break;
         case hx::typedCallFloat:
            pos += (int)sizeof(Float);
            break;
         case hx::typedCallString:
            pos += (int)sizeof(String);
            break;
         default:
            pos += (int)sizeof(hx::Object *);
      }
   }
   plan.argsEnd = pos;
   plan.thisFrom = (int)sizeof(CppiaClosure);
   for(size_t i=0; i<captureCopies.size(); i++)
   {
      const CaptureCopy &copy = captureCopies[i];
      Plan::Copy move = { (int)sizeof(CppiaClosure) + copy.capturePos, copy.stackPos, copy.size };
      plan.captures.push_back(move);
   }
   plan.resultSize = 0;
   plan.boxResult = (void *)boxRunEntryResult;
   plan.function = this;
   bool made = true;
   switch( (inKinds>>28) & 7 )
   {
      case hx::typedCallVoid:
         plan.resultHow = Plan::resultNone;
         break;
      case hx::typedCallInt:
         plan.resultHow = isBoolReturn ? Plan::resultIntOfBool : Plan::resultInt;
         made = returnType==etInt;
         break;
      case hx::typedCallBool:
         plan.resultHow = Plan::resultBoolOfInt;
         made = returnType==etInt;
         break;
      case hx::typedCallFloat:
         plan.resultHow = Plan::resultCopy;
         plan.resultSize = (int)sizeof(Float);
         made = returnType==etFloat;
         break;
      case hx::typedCallString:
         plan.resultHow = Plan::resultCopy;
         plan.resultSize = (int)sizeof(String);
         made = returnType==etString;
         break;
      case hx::typedCallObject:
         if (returnType==etObject)
         {
            plan.resultHow = Plan::resultCopy;
            plan.resultSize = (int)sizeof(hx::Object *);
         }
         else
         {
            plan.resultHow = Plan::resultBox;
            made = returnType==etInt || returnType==etFloat || returnType==etString;
         }
         break;
      default:
         made = false;
   }

   // The function compiled again as the entry, with the arguments taken and the
   //  result written in its own start and end, so the call is one call of
   //  compiled code. A native function's code is not the JIT's, and where the
   //  function cannot be compiled that way, the entry calls the code
   RunEntry *entry = new RunEntry();
   entry->kinds = inKinds;
   entry->entry = 0;
   if (made)
   {
      CppiaFunc fused = ownsCompiled ? generate(&plan) : 0;
      entry->entry = fused ? (hx::ScriptClosureRunEntry)fused : (hx::ScriptClosureRunEntry)CppiaCompiler::genRunEntry(plan);
   }
   entry->next = runEntries.load(std::memory_order_relaxed);
   runEntries.store(entry, std::memory_order_release);
   return entry->entry;
}

void genScriptClosureCall(CppiaCompiler *compiler, const JitVal &inClosure, int inFramePos,
                          int inSignature, bool inReturns, std::vector<JumpId> &outGeneral,
                          bool inBoxResult)
{
   typedef ScriptCallable::JitCaptureMove Move;
   JitReg closure = sJitTemp1;
   JitReg function = sJitTemp2;

   // A CppiaClosure, told by its vtable as scriptClosureTarget tells it. A call
   //  that wants no result has the signature of the arguments alone, which only
   //  callSigArgs can be, and any other has a return type, which only callSigFull
   //  can have
   compiler->move(closure.as(jtPointer), inClosure);
   outGeneral.push_back( compiler->compare(cmpP_EQUAL, closure.as(jtPointer), (void *)0) );
   outGeneral.push_back( compiler->compare(cmpP_NOT_EQUAL, closure.star(jtPointer), JitVal(hx::gScriptClosureVTable)) );
   compiler->move(function.as(jtPointer), closure.star(jtPointer, offsetof(CppiaClosure,function)));
   int signature = inReturns ? offsetof(ScriptCallable,callSigFull) : offsetof(ScriptCallable,callSigArgs);
   outGeneral.push_back( compiler->compare(cmpI_NOT_EQUAL, function.star(jtInt, signature), JitVal(inSignature)) );
   // One that wants an object takes any result but a Void function's, which goes
   //  the general way, as it always has
   if (inBoxResult)
      outGeneral.push_back( compiler->compare(cmpI_EQUAL, function.star(jtInt, offsetof(ScriptCallable,returnType)), JitVal((int)etVoid)) );

   // Not compiled yet, it compiles on the general way. Its captured variables go
   //  past the arguments, which this frame made room for, so the whole frame must
   //  fit before the function's own check of the stack
   JitTemp code(compiler, jtPointer);
   compiler->move(sJitTemp0.as(jtPointer), function.star(jtPointer, offsetof(ScriptCallable,compiled)));
   outGeneral.push_back( compiler->compare(cmpP_EQUAL, sJitTemp0.as(jtPointer), (void *)0) );
   compiler->move(code, sJitTemp0.as(jtPointer));
   compiler->move(sJitTemp0.as(jtInt), function.star(jtInt, offsetof(ScriptCallable,stackSize)));
   compiler->add(sJitTemp0.as(jtPointer), sJitTemp0.as(jtPointer), sJitCtxFrame);
   outGeneral.push_back( compiler->compare(cmpP_GREATER, sJitTemp0.as(jtPointer),
                            sJitCtx.star(jtPointer, offsetof(CppiaCtx,stackEnd))) );

   // What enterFrame writes: this, then each capture by its moves, a word at a
   //  time and then the 4 bytes past the words, from the closure to the frame
   int captures = (int)sizeof(CppiaClosure);
   compiler->move(JitFramePos(inFramePos, jtPointer), closure.star(jtPointer, captures));
   JitReg move = sJitTemp2;
   compiler->move(move.as(jtPointer), function.star(jtPointer, offsetof(ScriptCallable,jitCaptureMoveList)));
   for(int part=0; part<2; part++)
   {
      JitType type = part==0 ? jtPointer : jtInt;
      if (part==1)
      {
         // On 32 bits a word is 4 bytes, and the second part is always empty
         if (sizeof(void *)==sizeof(int))
            break;
         // Past the end of the first part
         compiler->add(move.as(jtPointer), move.as(jtPointer), JitVal((int)sizeof(Move)));
      }
      JumpId none = compiler->compare(cmpI_EQUAL, move.star(jtInt, offsetof(Move,stackPos)), JitVal(-1));
      LabelId next = compiler->addLabel();
      compiler->move(sJitTemp0.as(jtInt), move.star(jtInt, offsetof(Move,capturePos)));
      compiler->add(sJitTemp0.as(jtPointer), sJitTemp0.as(jtPointer), inClosure);
      compiler->move(sJitTemp1.as(jtInt), move.star(jtInt, offsetof(Move,stackPos)));
      compiler->add(sJitTemp1.as(jtPointer), sJitTemp1.as(jtPointer), sJitFrame);
      compiler->move(sJitTemp1.star(type, inFramePos), sJitTemp0.star(type, captures));
      compiler->add(move.as(jtPointer), move.as(jtPointer), JitVal((int)sizeof(Move)));
      compiler->compare(cmpI_NOT_EQUAL, move.star(jtInt, offsetof(Move,stackPos)), JitVal(-1), next);
      compiler->comeFrom(none);
   }

   compiler->call(code, sJitCtx);
   if (inBoxResult)
   {
      // In the third argument's register, which taking the first two leaves alone
      compiler->add(sJitTemp2.as(jtPointer), sJitFrame.as(jtPointer), JitVal(inFramePos));
      compiler->callNative((void *)boxDirectResult, sJitCtx, inClosure, sJitTemp2.as(jtPointer));
   }
}

void genKnownClosureCall(CppiaCompiler *compiler, const JitVal &inClosure, int inFramePos,
                         ScriptCallable *inFunction, std::vector<JumpId> &outGeneral,
                         bool inBoxResult)
{
   JitReg closure = sJitTemp1;
   compiler->move(closure.as(jtPointer), inClosure);

   // The function's frame, at inFramePos in this one and already in ctx->frame,
   //  must fit before its own check of the stack
   compiler->add(sJitTemp0.as(jtPointer), sJitCtxFrame, JitVal(inFunction->stackSize));
   outGeneral.push_back( compiler->compare(cmpP_GREATER, sJitTemp0.as(jtPointer),
                            sJitCtx.star(jtPointer, offsetof(CppiaCtx,stackEnd))) );

   // What enterFrame writes: this, then each capture by its moves, a word and
   //  then the 4 bytes past the words at a time, from the closure to the frame
   int captures = (int)sizeof(CppiaClosure);
   compiler->move(JitFramePos(inFramePos, jtPointer), closure.star(jtPointer, captures));
   const ScriptCallable::JitCaptureMove *move = inFunction->jitCaptureMoveList;
   for(int part=0; part<2; part++, move++)
   {
      JitType type = part==0 ? jtPointer : jtInt;
      for(; move->stackPos!=-1; move++)
         compiler->move(JitFramePos(inFramePos + move->stackPos, type), closure.star(type, captures + move->capturePos));
   }

   compiler->call(JitVal((void *)inFunction->getCompiled()), sJitCtx);
   if (inBoxResult)
   {
      // In the third argument's register, which taking the first two leaves alone
      compiler->add(sJitTemp2.as(jtPointer), sJitFrame.as(jtPointer), JitVal(inFramePos));
      compiler->callNative((void *)boxDirectResult, sJitCtx, inClosure, sJitTemp2.as(jtPointer));
   }
}
#endif






// --- CppiaFunction ----

CppiaFunction::CppiaFunction(CppiaModule *inCppia,bool inIsStatic,bool inIsDynamic) :
   cppia(*inCppia), isStatic(inIsStatic), isDynamic(inIsDynamic), funExpr(0), body(0)
{
   linked = false;
   vtableSlot = -1;
}

void CppiaFunction::load(CppiaStream &stream,bool inExpectBody)
{
   nameId = stream.getStringId();
   name = cppia.strings[ nameId ].utf8_str();
   stream.module->creatingFunction = name.c_str();
   returnType = stream.getTypeId();
   argCount = stream.checkCount(stream.getInt());
   DBGLOG("  Function %s(%d) : %s %s%s\n", name.c_str(), argCount, cppia.typeStr(returnType), isStatic?"static":"instance", isDynamic ? " DYNAMIC": "");
   args.resize(argCount);
   for(int a=0;a<argCount;a++)
   {
      ArgInfo &arg = args[a];
      arg.nameId = stream.getStringId();
      arg.optional = stream.getBool();
      arg.typeId = stream.getTypeId();
      DBGLOG("    arg %c%s:%s\n", arg.optional?'?':' ', cppia.identStr(arg.nameId), cppia.typeStr(arg.typeId) );
   }
   if (inExpectBody)
   {
      // A body is a function, or for an abstract function a bare RETURN, which
      //  is never run. A class's __init__ is an expression of any kind, which
      //  the class runs as it is. Neither is a ScriptCallable, so neither has
      //  a funExpr. A malformed file can give any other expression
      body = createCppiaExpr(stream);
      funExpr = dynamic_cast<ScriptCallable *>(body);
      if (!funExpr && name!="__init__" && std::string(body->getName())!="RetVal")
         throw "Function body is not a function";
      // A dynamic function's value is a closure of the function, made as its
      //  class boots or an instance is made, so it cannot be abstract
      if (!funExpr && isDynamic)
         throw "Dynamic function is not a function";
      if (funExpr)
         funExpr->isLocal = false;
   }
   stream.module->creatingFunction = 0;
}

void CppiaFunction::link( )
{
   if (!linked)
   {
      linked = true;
      if (funExpr)
      {
         funExpr = (ScriptCallable *)(funExpr->link(cppia));
         // A constructor's frame holds the new object
         ScriptCallable *callable = dynamic_cast<ScriptCallable *>((CppiaExpr *)funExpr);
         if (callable && isStatic && name!="new")
            callable->staticEntry = true;
      }
   }
}

#ifdef CPPIA_JIT
void CppiaFunction::compile()
{
   // An abstract function's body is a bare RETURN, not a FUN
   ScriptCallable *callable = dynamic_cast<ScriptCallable *>((CppiaExpr *)funExpr);
   if (callable)
      callable->compile();
}
#endif



}
