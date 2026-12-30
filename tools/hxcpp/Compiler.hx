import haxe.crypto.Md5;
import haxe.io.Path;
import sys.FileSystem;
using StringTools;

private class FlagInfo
{
   var flag:String;
   var tag:String;
   public function new(inFlag:String, inTag:String)
   {
      flag = inFlag;
      tag = inTag;
   }
   public function add(args:Array<String>, inFilter:Array<String>)
   {
      var allowSpace = inFilter.indexOf("nvcc")<0;
      if ((tag==""&&allowSpace) || inFilter.indexOf(tag)>=0)
         args.push(flag);
   }
   public function toString():String
   {
      if (tag=="")
         return flag;
      else
         return '$flag($tag)';
   }
}

enum Language {
   C;
   Cxx;
   ObjC;
   ObjCxx;
}

class Compiler
{
   // Longest object file base name kept as it is; longer ones are cut and hashed
   static inline var MAX_OBJ_NAME = 48;

   private var mFlags:Array<FlagInfo>;
   public var mCFlags:Array<String>;
   public var mNvccFlags:Array<String>;
   public var mMMFlags:Array<String>;
   public var mCPPFlags:Array<String>;
   public var mOBJCFlags:Array<String>;
   public var mPCHFlags:Array<String>;
   public var mAsmFlags:Array<String>;
   public var mAddGCCIdentity:Bool;
   public var mExe:String;
   public var mAsmExe:String;
   public var mOutFlag:String;
   public var mObjDir:String;
   public var mRelObjDir:String;
   public var mExt:String;

   public var mPCHExt:String;
   public var mPCHCreate:String;
   public var mPCHUse:String;
   public var mPCHFilename:String;
   public var mPCH:String;
   // Whether the last precompile built the header rather than reusing it
   public var mPCHRebuilt:Bool = false;
   // What the last one built outside the cache includes, when the compiler
   //  says
   var mPchIncludes:Array<String>;

   public var mRcExe:String;
   public var mRcExt:String;
   public var mRcFlags:Array<String>;

   public var mGetCompilerVersion:String;
   public var mCompilerVersion:String;
   public var mCompilerVersionString:String;
   public var mCached:Bool;

   public var mID:String;

   //testing...
   public var useCacheInPlace = true;
   //public var useCacheInPlace = false;

   public function new(inID,inExe:String)
   {
      mFlags = [];
      mCFlags = [];
      mNvccFlags = [];
      mCPPFlags = [];
      mOBJCFlags = [];
      mMMFlags = [];
      mPCHFlags = [];
      mAsmFlags = [];
      mAddGCCIdentity = false;
      mCompilerVersion = null;
      mRcExt = ".res";
      mObjDir = "obj";
      mOutFlag = "-o";
      mExe = inExe;
      mAsmExe = inExe;
      mID = inID;
      mExt = ".o";
      mCached = false;
      mRcFlags = [];
   }

   public function getFlagStrings()
   {
      var result = new Array<String>();
      for(f in mFlags)
         result.push( f.toString() );
      return result;
   }

   public function addFlag(inFlag:String, inTag:String)
   {
      mFlags.push( new FlagInfo(inFlag, inTag) );
   }


   public function objToAbsolute()
   {
      if (mRelObjDir==null)
         mRelObjDir = mObjDir;
      mObjDir = Path.normalize( PathManager.combine( Sys.getCwd(), mRelObjDir ) );
   }

   public function getTargetPrefix()
   {
      var dir = mRelObjDir!=null ? mRelObjDir : mObjDir;
      dir = dir.split("\\").join("/");
      var parts = dir.split("/");
      // Trailing slash?
      var prefix = parts.pop();
      if (prefix=="")
         prefix = parts.pop();
      if (prefix==null)
         prefix = "";
      prefix = prefix.split("-").join("_");
      return prefix;
   }

   function addIdentity(ext:String,ioArgs:Array<String>)
   {
      var lang = switch ext {
         case "c": C;
         case "m": ObjC;
         case "mm": ObjCxx;
         case "cpp", "c++", "cc", "cxx": Cxx;
         default: null;
      }
      if (mAddGCCIdentity)
      {
         var identity = switch (lang)
           {
              case C : "c";
              case ObjC : "objective-c";
              case ObjCxx : "objective-c++";
              case Cxx : "c++";
              default:"";
         }
         if (identity!="")
         {
            ioArgs.push("-x");
            ioArgs.push(identity);
         }
      }
      return lang;
   }

   function addStandard(lang: Language, inFile: {
		var mCStandard:Null<Int>;
		var mCxxStandard:Null<Int>;
		var mObjCStandard:Null<Int>;
		var mObjCxxStandard:Null<Int>;
   }, args:Array<String>) {
		switch (lang) {
			case C:
				if (inFile.mCStandard != null) {
					if (BuildTool.isMsvc()) {
						if (inFile.mCStandard > 17) {
							args.push('/std:clatest');
						} else if (inFile.mCStandard >= 11) {
							args.push('/std:c${inFile.mCStandard}');
						}
					} else {
						args.push('-std=c${inFile.mCStandard}');
					}
				}
			// With no Objective-C or Objective-C++ standard of its own, a file
			//  follows its C or C++ one
			case ObjC:
				var standard = inFile.mObjCStandard != null ? inFile.mObjCStandard : inFile.mCStandard;
				if (standard != null) {
					args.push('-std=c${standard}');
				}
			case ObjCxx:
				var standard = inFile.mObjCxxStandard != null ? inFile.mObjCxxStandard : inFile.mCxxStandard;
				if (standard != null) {
					args.push('-std=c++${standard}');
				}
			case Cxx:
				if (inFile.mCxxStandard != null) {
					if (BuildTool.isMsvc()) {
						if (inFile.mCxxStandard > 20) {
							args.push('/std:c++latest');
						} else if (inFile.mCxxStandard >= 14) {
							args.push('/std:c++${inFile.mCxxStandard}');
						}
					} else {
						args.push('-std=c++${inFile.mCxxStandard}');
					}
				}
		}
   }

   function addOptimTags(tagFilter:Array<String>)
   {
      var optimFlags = (tagFilter.indexOf("debug") >= 0 ? 1 : 0) +
                       (tagFilter.indexOf("release") >= 0 ? 1 : 0) +
                       (tagFilter.indexOf("optim-std") >= 0 ? 1 : 0) +
                       (tagFilter.indexOf("optim-none") >= 0 ? 1 : 0) +
                       (tagFilter.indexOf("optim-size") >= 0 ? 1 : 0);
      if (optimFlags==0)
         tagFilter.push("optim-std");
      else if (optimFlags>1)
         Log.error("More than one optimization tag has been set:" + tagFilter);
   }


   public function getCompilerDefines(inTags:String)
   {
      var args = new Array<String>();
      var tagFilter = inTags.split(",");
      addOptimTags(tagFilter);
      for(flag in mFlags)
         flag.add(args,tagFilter);
      return args;
   }

   public function getArgs(inFile:File)
   {
      var nvcc = inFile.isNvcc();
      var asm = inFile.isAsm();
      var isRc = mRcExe!=null && inFile.isResource();
      var args = nvcc ? inFile.mGroup.mCompilerFlags.concat( BuildTool.getNvccFlags() ) :
                       inFile.mCompilerFlags.concat(inFile.mGroup.mCompilerFlags);
      var tagFilter = inFile.getTags().split(",");
      addOptimTags(tagFilter);
      if (!isRc && !asm)
         for(flag in mFlags)
            flag.add(args,tagFilter);
      var ext = mExt.toLowerCase();
      var ext = new Path(inFile.mName).ext;
      if (ext!=null)
         ext = ext.toLowerCase();
      else
         Log.error("Unkown extension for " + inFile.mName);


      var lang = addIdentity(ext,args);
      if (lang != null) {
         addStandard(lang, inFile, args);
      }

      if (asm)
         args = args.concat(mAsmFlags);
      else if (nvcc)
         args = args.concat(mNvccFlags);
      else if (isRc)
         args = args.concat(mRcFlags);
      else if (ext=="c")
         args = args.concat(mCFlags);
      else if (ext=="m")
         args = args.concat(mOBJCFlags);
      else if (ext=="mm")
         args = args.concat(mMMFlags);
      else if (ext=="cpp" || ext=="c++" || ext=="cc")
         args = args.concat(mCPPFlags);

      if (usesPch(inFile))
      {
         var pchDir = getPchDir(inFile.mGroup);
         switch (mPCH) {
            case "msvc":
               args.push(mPCHUse + inFile.mGroup.mPrecompiledHeader + ".h");
               args.push(mPCHFilename + pchDir + "/" + inFile.mGroup.getPchName() + mPCHExt);
            case "gcc":
               args.unshift("-I"+pchDir);
            case "clang":
               args.push("-include-pch");
               args.push(pchDir + "/" + inFile.mGroup.getPchName() + mPCHExt);
         }
      }

      return args;
   }

   // What an object outside the cache is compiled with, for its record
   public function getCommand(inFile:File):Array<String>
   {
      return [ getExe(inFile) + " " + mCompilerVersionString ].concat(getArgs(inFile));
   }

   function getExe(inFile:File):String
   {
      if (inFile.isAsm())
         return inFile.getAsmExe(mAsmExe);
      if (inFile.isNvcc())
         return BuildTool.getNvcc();
      return mRcExe!=null && inFile.isResource() ? mRcExe : mExe;
   }

   // Whether the compiler can write down which headers inFile includes
   public function saysIncludes(inFile:File):Bool
   {
      return getIncludesArgs(inFile, "")!=null;
   }

   // What has the compiler write the headers inFile includes to inOutput.
   //  Null for one that cannot, and for a file whose own flags ask for them
   function getIncludesArgs(inFile:File, inOutput:String):Array<String>
   {
      if (inFile.isNvcc() || inFile.isAsm() || (mRcExe!=null && inFile.isResource()))
         return null;
      return getGroupIncludesArgs(inFile.mCompilerFlags.concat(inFile.mGroup.mCompilerFlags), inOutput);
   }

   function getGroupIncludesArgs(inFlags:Array<String>, inOutput:String):Array<String>
   {
      if (BuildTool.isMsvc() && !BuildTool.isMsvcLlvm())
      {
         // From Visual Studio 2019 16.7
         var version = ~/\b([0-9]+)\.([0-9]+)\.[0-9]+/;
         if (mCompilerVersionString==null || !version.match(mCompilerVersionString))
            return null;
         var major = Std.parseInt(version.matched(1));
         if (major<19 || (major==19 && Std.parseInt(version.matched(2))<27))
            return null;
         return [ "-sourceDependencies", inOutput ];
      }
      for(flag in inFlags)
         if (~/^-M[DFGMPQT]*$/.match(flag))
            return null;
      var args = [ "-MD", "-MF", inOutput, "-MT", "o" ];
      return BuildTool.isMsvc() ? [ for(arg in args) "-clang:" + arg ] : args;
   }

   // The files in the list the compiler wrote to inName, but for what the
   //  build makes on the way. Null when there is none, or it names a file
   //  that is not found by its name, as one with letters of another code page
   function readIncludes(inName:String, inSkip:String):Array<String>
   {
      var includes = new Array<String>();
      try
      {
         if (!FileSystem.exists(inName))
            return null;
         var content = sys.io.File.getContent(inName);
         FileSystem.deleteFile(inName);
         var paths = content.startsWith("{") ? readJsonIncludes(content) : readMakeIncludes(content);
         var skip = inSkip==null ? null : Path.normalize(inSkip);
         // A precompiled header is made again whenever something is compiled,
         //  from headers that are named too. The others are made by an #import
         var made = ~/\.(gch|pch|tlh|tli)$/i;
         for(path in paths)
         {
            if (made.match(path) || (skip!=null && Path.normalize(path)==skip))
               continue;
            if (!ObjRecord.canRead(path))
               return null;
            includes.push(path);
         }
      }
      catch(e:Dynamic)
      {
         return null;
      }
      return includes;
   }

   // Cl.exe's: ... "Includes": [ "c:\\one.h", "c:\\two.h" ], ...
   static function readJsonIncludes(inContent:String):Array<String>
   {
      var paths = new Array<String>();
      var start = inContent.indexOf('"Includes"');
      if (start<0)
         return paths;
      var parts = inContent.substr(inContent.indexOf("[",start)).split('"');
      var i = 1;
      // Between two names there is a comma, and after the last one a bracket
      while(i<parts.length && parts[i-1].indexOf("]")<0)
      {
         paths.push(parts[i].split("\\\\").join("/"));
         i += 2;
      }
      return paths;
   }

   // The rule gcc and clang write for make: o: one.cpp one.h \ two.h
   static function readMakeIncludes(inContent:String):Array<String>
   {
      var paths = new Array<String>();
      var path = new StringBuf();
      var length = 0;
      var add = function(inPart:String) { path.add(inPart); length += inPart.length; };
      var end = function()
      {
         if (length>0)
            paths.push(path.toString());
         path = new StringBuf();
         length = 0;
      };
      // Each part but the first follows a backslash, which escapes a space, a
      //  # or the end of a line, and stands for itself before anything else
      var parts = inContent.substr(inContent.indexOf(":")+1).split("\r").join("").split("\\");
      for(i in 0...parts.length)
      {
         var part = parts[i];
         if (i>0)
         {
            var next = part.charAt(0);
            if (next==" " || next=="#")
            {
               add(next);
               part = part.substr(1);
            }
            else if (next!="\n")
               add("\\");
         }
         var words = part.split("\n").join(" ").split("$$").join("$").split(" ");
         for(w in 0...words.length)
         {
            if (w>0)
               end();
            if (words[w]!="")
               add(words[w]);
         }
      }
      end();
      return paths;
   }

   // Whether inFile is compiled with its group's precompiled header
   function usesPch(inFile:File)
   {
      if (!inFile.mGroup.isPrecompiled() || inFile.isNvcc() || inFile.isAsm() || (mRcExe!=null && inFile.isResource()))
         return false;
      // The precompiled header is built with the group's standard, and a file
      //  with its own cannot use it: MSVC and clang both refuse (libhxcpp #472)
      if (inFile.getTags()!=inFile.mGroup.getTags() || inFile.mCxxStandard!=inFile.mGroup.mCxxStandard)
         return false;
      var ext = Path.extension(inFile.mName).toLowerCase();
      return ext=="cpp" || ext=="c++" || ext=="cc";
   }

   // Whether inFile's object links only with the object made with the very
   //  precompiled header it was compiled with. Cl.exe signs a header with the
   //  path it is made at, which in the cache is a new one each time, so one
   //  made again from the same source is another header to the linker
   //  (LNK2011). Clang-cl signs none
   function needsItsPch(inFile:File)
   {
      return needsPchObj() && !BuildTool.isMsvcLlvm() && usesPch(inFile);
   }

   // Whether the object in the cache at inName was compiled with an earlier
   //  precompiled header than the one there now, made at inPchTimeStamp, or
   //  another build has removed it since it was found
   public function hasOlderPch(inName:String, inFile:File, inPchTimeStamp:Float)
   {
      if (!objInCache(inFile) || !needsItsPch(inFile))
         return false;
      return try FileSystem.stat(inName).mtime.getTime()<inPchTimeStamp catch(e:Dynamic) true;
   }

   public function createEmbedFile(srcName:String, destName:String, embedName:String, scramble:String)
   {
      try
      {
          var content = sys.io.File.getContent(srcName);
          var output = new Array<String>();

          if (scramble==null)
          {
             output.push( 'const char *$embedName = ' );
             content = content.split("\r").join("");
             content = content.split("\\").join( String.fromCharCode(1) );
             content = content.split('"').join('\\"');
             content = content.split(String.fromCharCode(1)).join("\\\\" );
             var lines = content.split("\n");
             for(line in lines)
                 output.push( '"$line\\n"' );
             output.push(";\n");
          }
          else
          {
             var bytes = haxe.io.Bytes.ofString(content);
             var byteLen = bytes.length;
             var key = haxe.io.Bytes.ofString(scramble);
             var keyLen = key.length;
             var state = 0;
             var line = "";

             output.push( 'int ${embedName}_len = $byteLen;' );
             output.push( 'static const unsigned char data[] = {' );
             for(i in 0...byteLen)
             {
                var ch = bytes.get(i);
                state = (((state + key.get(i%keyLen)) ^ ch) & 0xff);
                line += state + ",";
                if ( (i%10)==9 )
                {
                   output.push(line);
                   line = "";
                }
             }
             if (line!="")
                output.push(line);
             output.push( '};' );
             output.push( 'const unsigned char * $embedName = data;' );
          }
          sys.io.File.saveContent(destName, output.join("\n") );
      }
      catch(e:Dynamic)
      {
         Log.warn('Error creating $destName from $srcName: $e');
      }
   }

   public function cleanTmp(file:String)
   {
      if (BuildTool.keepTemp())
         return;

      try
      {
         if (file!=null && FileSystem.exists(file))
            FileSystem.deleteFile(file);
      }
      catch(e:Dynamic) { }
   }

   // Whether the object in the cache at inName will do for inFile: not
   //  older than the precompiled header compiled with it, nor than the source
   //  in a group that respects timestamps
   function cachedObjUsable(inName:String, inFile:File, pchTimeStamp:Null<Float>)
   {
      if (pchTimeStamp==null && !inFile.mGroup.mRespectTimestamp)
         return true;
      var time = FileSystem.stat(inName).mtime.getTime();
      if (pchTimeStamp!=null && time<pchTimeStamp)
         return false;
      if (inFile.mGroup.mRespectTimestamp && time<FileSystem.stat(inFile.mDir + "/" + inFile.mName).mtime.getTime())
         return false;
      return true;
   }

   // Moves an object compiled for the cache under a name of this build's own
   //  to its name. One there that will do was compiled from the same source
   //  and flags by another build, and is kept
   function putObjInPlace(inMade:String, inName:String, inFile:File, pchTimeStamp:Null<Float>)
   {
      if (inMade==inName)
         return;
      if (!CompileCache.putInPlace(inMade, inName, function() return cachedObjUsable(inName, inFile, pchTimeStamp), 30))
      {
         CompileCache.removeEntry(inMade);
         Log.error("Could not replace \"" + inName + "\", which another build has open");
      }
   }

   public function compile(inFile:File,inTid:Int,headerFunc:Void->Void,pchTimeStamp:Null<Float>,inProgress:Progress)
   {
      var obj_name = getObjName(inFile);
      var args = getArgs(inFile);
      var nvcc = inFile.isNvcc();
      var asm = inFile.isAsm();
      var exe = asm ? inFile.getAsmExe(mAsmExe) : nvcc ? BuildTool.getNvcc() : mExe;
      var nasm = asm && (exe.endsWith("nasm") || exe.endsWith("nasm.exe"));
      var isRc =  mRcExe!=null && inFile.isResource();
      if (isRc)
         exe = mRcExe;

      var found = false;
      var cacheName:String = null;
      // An object outside the cache is named for its source alone, so it
      //  keeps a record of what it is compiled from (ObjRecord)
      var recorded = !objInCache(inFile);
      var command = recorded ? getCommand(inFile) : null;
      var started = recorded ? ObjRecord.start(obj_name) : 0;
      // One name for each thread, shorter than an object's
      var includes = mObjDir + "/includes" + (inTid<0 ? 0 : inTid);
      var includesArgs = recorded ? getIncludesArgs(inFile, includes) : null;
      if (mCompilerVersion!=null && inFile.mGroup.isCached())
      {
         cacheName = getHashedName(inFile, args);
         if (useCacheInPlace)
         {
            //Log.info(""," link cache for " + obj_name );
            obj_name = cacheName;
         }

         if (FileSystem.exists(cacheName) && cachedObjUsable(cacheName, inFile, pchTimeStamp))
         {
            //Log.info(""," copy cache for " + obj_name );
            if (!useCacheInPlace)
            {
               sys.io.File.copy(cacheName, obj_name);
               writeRecord(inFile, obj_name, started, command, null, null);
            }
            found = true;
         }
      }

      if (!found)
      {
         if (headerFunc!=null)
            headerFunc();

         var tmpFile:String = null;
         var delayedFilename:String = null;
         if (includesArgs!=null)
         {
            cleanTmp(includes);
            args = args.concat(includesArgs);
         }

         if (inFile.mEmbedName!=null)
         {
            var srcDir =  Path.directory( inFile.mDir + "/" + inFile.mName);
            tmpFile = new Path( srcDir + "/" + inFile.mEmbedName + ".cpp").toString();
            Log.v("Creating temp file " + tmpFile);
            createEmbedFile( inFile.mDir + "/" + inFile.mName, tmpFile, inFile.mEmbedName, inFile.mScramble );
            args.push( tmpFile );
         }
         else
         {
            if (isRc)
               delayedFilename = (new Path( inFile.mDir + inFile.mName)).toString();
            else
               args.push( (new Path( inFile.mDir + inFile.mName)).toString() );
         }

         var out = (nvcc||nasm) ? "-o " : mOutFlag;
         if (out.substr(-1)==" ")
         {
            args.push(out.substr(0,out.length-1));
            out = "";
         }

         // An object in the cache is compiled under a name of this build's
         //  own and then moved to its name, as another build can compile the
         //  same one at the same time, or link it while this one writes it
         var made = cacheName!=null && useCacheInPlace ? CompileCache.getTempName(obj_name) : obj_name;
         args.push(out + made);

         if (delayedFilename!=null)
           args.push(delayedFilename);

         var tagInfo = inFile.mTags==null ? "" : " " + inFile.mTags.split(",");

         var fileName = inFile.mName;
         var split = fileName.split ("/");
         if (split.length > 1)
         {
            fileName = " \x1b[2m-\x1b[0m \x1b[33m" + split.slice(0, split.length - 1).join("/") + "/\x1b[33;1m" + split[split.length - 1] + "\x1b[0m";
         }
         else
         {
            fileName = " \x1b[2m-\x1b[0m \x1b[33;1m" + fileName + "\x1b[0m";
         }
         fileName += " \x1b[3m" + tagInfo + "\x1b[0m";


         if (inTid >= 0)
         {
            if (BuildTool.threadExitCode == 0)
            {
               if (!Log.verbose)
               {
                  Log.info(" " + inProgress.label() + fileName);
               }
               var err = ProcessManager.runProcessThreaded(exe, args, null);
               cleanTmp(tmpFile);
               if (err!=0)
               {
                  // The error first: when the delete threw, as it does for a
                  //  read-only object or one another process has open, it was
                  //  lost, and the old object was linked (libhxcpp #471)
                  BuildTool.setThreadError(err);
                  try
                  {
                     if (FileSystem.exists(made))
                        FileSystem.deleteFile(made);
                  }
                  catch(e:Dynamic) { }
               }
               else
               {
                  putObjInPlace(made, obj_name, inFile, pchTimeStamp);
                  if (recorded)
                     writeRecord(inFile, obj_name, started, command, includes, tmpFile);
                  inProgress.fileDone();
               }
            }
         }
         else
         {
            if (!Log.verbose)
            {
               Log.info(" " + inProgress.label() + fileName);
            }
            var result = ProcessManager.runProcessThreaded(exe, args, null);
            cleanTmp(tmpFile);
            if (result!=0)
            {
               if (FileSystem.exists(made))
                  FileSystem.deleteFile(made);
               Tools.exit (result);
               //throw "Error : " + result + " - build cancelled";
            }
            putObjInPlace(made, obj_name, inFile, pchTimeStamp);
            if (recorded)
               writeRecord(inFile, obj_name, started, command, includes, tmpFile);
            inProgress.fileDone();
         }

         if (cacheName!=null && !useCacheInPlace)
         {
            Log.info("", " caching " + cacheName);
            sys.io.File.copy(obj_name, cacheName);
         }
      }

      return obj_name;
   }

   // inIncludes: where the compiler wrote what it read, if it did
   function writeRecord(inFile:File, inObj:String, inStarted:Float, inCommand:Array<String>, inIncludes:String, inSkip:String)
   {
      var known = saysIncludes(inFile);
      var read:Array<String> = null;
      if (known)
      {
         read = inIncludes==null ? null : readIncludes(inIncludes, inSkip);
         // Cl.exe names no header that is in the precompiled one
         var inPch = usesPch(inFile);
         read = read==null || (inPch && mPchIncludes==null) ? inFile.mGroup.mHeaderDepends :
                inPch ? read.concat(mPchIncludes) : read;
      }
      ObjRecord.write(inObj, inStarted, inCommand, inFile.getInputs(known), read);
   }

   public function createCompilerVersion()
   {
      if ( mCompilerVersion==null)
      {
         var versionString = "";
         var command = "";

         if (mGetCompilerVersion==null)
         {
            command = mExe + " --version";
            versionString = ProcessManager.readStdout(mExe,["--version"]).join(" ");
         }
         else
         {
            command = mGetCompilerVersion;
            versionString = ProcessManager.readStderr(mGetCompilerVersion,[]).join(" ");
         }

         if (versionString=="" || versionString==null)
            Log.error("Could not deduce compiler version with " + command);

         Log.info("", "Compiler version: " +  versionString);

         mCompilerVersionString = versionString;
         mCompilerVersion = Md5.encode(versionString);
         mCached = true;
      }

      return mCached;
   }

   function getObjName(inFile:File)
   {
      var isRc = mRcExe!=null && inFile.isResource();

      var path = new Path(inFile.mName);
      var dirId = Md5.encode(BuildTool.targetKey + path.dir + inFile.mGroup.mId).substr(0,8) + "_";
      var file = path.file;
      // A generic instance is named after its parameter's whole path, so keep
      // its object path from reaching MAX_PATH before the source does (libhxcpp #356)
      if (file.length > MAX_OBJ_NAME)
         file = file.substr(0, MAX_OBJ_NAME - 9) + "_" + Md5.encode(file).substr(0,8);

      return PathManager.combine(mObjDir, inFile.mGroup.mObjPrefix + dirId + file + (isRc ? mRcExt : mExt) );
   }

   function getHashedName(inFile:File, args:Array<String>)
   {
      var sourceName = inFile.mDir + inFile.mName;
      var contents = sys.io.File.getContent(sourceName);
      if (contents!="")
      {
         var md5 = Md5.encode(contents + args.join(" ") +
             inFile.mGroup.mDependHash + mCompilerVersion + inFile.mDependHash );
         // Trimming tells by the name which header the object needs
         var pch = needsItsPch(inFile) ? "-" + Path.withoutDirectory(getPchDir(inFile.mGroup)) : "";
         return CompileCache.getCacheName(inFile.getCacheProject(),md5,pch + mExt);
      }
      else
         throw "Unkown source contents " + sourceName;
      return "";
   }

   public function getCacheString(inFile:File)
   {
      var args = getArgs(inFile);
      return ("<contents>" + args.join(" ") + " " + inFile.mGroup.getDependString() +  " " + mCompilerVersionString + " " + inFile.getDependString() );
   }

   // An object in the cache, linked from there, is named by what it is
   //  compiled from
   public function objInCache(inFile:File)
   {
      return mCompilerVersion!=null && useCacheInPlace && inFile.mGroup.isCached();
   }

   public function getCachedObjName(inFile:File)
   {
      if (objInCache(inFile))
      {
         //trace(inFile.mName + " " + inFile.getTags().split(",") + " " + getFlagStrings() + " " + getArgs(inFile));
         return getHashedName(inFile, getArgs(inFile));
      }
      else
         return getObjName(inFile);
   }

   public function needsPchObj()
   {
      return mPCH == "msvc";
   }

/*
   public function getPchObjName(group:FileGroup)
   {
      var pchDir = getPchDir(group);
      if (pchDir != "")
         return pchDir + "/" + group.getPchName() + mExt;
      throw "Missing precompiled directory name";
   }
*/
   public function getPchCompileFlags(inGroup:FileGroup)
   {
      var args = inGroup.mCompilerFlags.copy();
      var tags = inGroup.mTags.split(",");
      addOptimTags(tags);
      for(flag in mFlags)
         flag.add(args,tags);
      addStandard(Cxx, inGroup, args);

      return  args.concat( mCPPFlags );
   }

   public function getPchDir(inGroup:FileGroup)
   {
      if (!inGroup.isCached())
         return inGroup.getPchDir(mObjDir);

      var args = getPchCompileFlags(inGroup);
      var md5 = Md5.encode(args.join(" ") + inGroup.mPrecompiledHeader +
                    inGroup.mDependHash + mCompilerVersion );
      return CompileCache.getPchDir(inGroup.getCacheProject(),md5);
   }

   // Clang keeps the date of each header in a precompiled header, and refuses
   //  it once one differs, though the content is the same. The cache finds a
   //  precompiled header by content, so a fresh clone, a branch switched and
   //  back, or a restored CI cache stopped the next compile with "has been
   //  modified since the precompiled header was built". The dates it was made
   //  with are kept beside it, and it is made again when one differs, earlier
   //  or later. Clang-cl's /Yu does the same; cl.exe and gcc do not check
   function pchChecksDates()
   {
      return mPCH=="clang" || (mPCH=="msvc" && BuildTool.isMsvcLlvm());
   }

   // The precompiled header and every header the group depends on, which
   //  for hxcpp.h is every header it includes (libhxcpp #469)
   function getPchDates(inGroup:FileGroup)
   {
      var header = inGroup.mPrecompiledHeaderDir + "/" + inGroup.mPrecompiledHeader + ".h";
      var paths = inGroup.mCacheDepends.indexOf(header)<0 ? [header].concat(inGroup.mCacheDepends) : inGroup.mCacheDepends;
      var lines = new Array<String>();
      for(path in paths)
         lines.push( (FileSystem.exists(path) ? Std.string(FileSystem.stat(path).mtime.getTime()) : "missing") + " " + path );
      return lines.join("\n");
   }

   // Clang-cl keeps the path and the date of the source a precompiled header
   //  was made from in it too, and reads that source again with it. So the
   //  source of one in the cache has a directory of its own beside the one
   //  that is moved into place, and is written once
   function getCachedPchSource(inDir:String, inFile:String, inHeader:String):String
   {
      var dir = inDir + CompileCache.PCH_SOURCE;
      var source = dir + "/" + inFile + ".cpp";
      if (!FileSystem.exists(source))
      {
         PathManager.mkdir(dir);
         var made = CompileCache.getTempName(source);
         sys.io.File.saveContent(made, "#include <" + inHeader + ".h>\n");
         // Another build can have written it first
         if (!CompileCache.tryRename(made, source))
            CompileCache.removeEntry(made);
      }
      return source;
   }

   static function readDates(inName:String):String
   {
      try {
         if (FileSystem.exists(inName))
            return sys.io.File.getContent(inName);
      } catch(e:Dynamic) { }
      return null;
   }

   public function precompile(inGroup:FileGroup, inReuseIfPossible:Bool)
   {
      // header will be like "hxcpp" or "wx/wx"
      var header = inGroup.mPrecompiledHeader;
      // file will be like "hxcpp" or "wx"
      var file = inGroup.getPchName();

      var args = getPchCompileFlags(inGroup);

      // Local output dir
      var dir = getPchDir(inGroup);

      // Like objs/hxcpp.pch or objs/wx.gch
      var pch_name = dir + "/" + file + mPCHExt;
      // No obj needed for gcc
      var obj = mPCH=="msvc" ? PathManager.combine(dir, file + mExt) : null;
      var dates = inGroup.isCached() && pchChecksDates() ? getPchDates(inGroup) : null;
      var cachedSource:String = null;
      if (inGroup.isCached() && mPCH=="msvc" && BuildTool.isMsvcLlvm())
      {
         cachedSource = getCachedPchSource(dir, file, header);
         // Trimming the cache can remove it, and one written again is later
         dates += "\n" + Std.string(FileSystem.stat(cachedSource).mtime.getTime()) + " " + cachedSource;
      }
      var complete = function() return FileSystem.exists(pch_name) && (obj==null || FileSystem.exists(obj));
      // One made when its headers had other dates is made again
      var usable = function() return complete() && (dates==null || readDates(dir + "/" + file + ".dates")==dates);
      mPCHRebuilt = false;
      mPchIncludes = null;
      if (inGroup.isCached() || inReuseIfPossible)
      {
         if (usable())
            return obj;
         if (dates!=null && complete())
            Log.v('Headers of $pch_name have other dates than when it was made');
      }
      mPCHRebuilt = true;

      args = args.concat( mPCHFlags );

      // One in the cache is made in a directory of this build's own and moved
      //  to its own whole: another build can make the same one at the same
      //  time, and one compiled with it must find its object beside it
      var made = inGroup.isCached() ? CompileCache.getTempName(dir) : dir;
      var made_pch = made + "/" + file + mPCHExt;
      //Log.info("", "Make pch dir " + made );
      PathManager.mkdir(made);

      if (mPCH == "msvc")
      {
         args.push( mPCHCreate + header + ".h" );
         if (!BuildTool.isMsvcLlvm()) {
            var symbol = "link" + Md5.encode( obj );
            args.push( "-Yl" + symbol  );
         }

         if (cachedSource!=null)
            args.push( cachedSource );
         else
         {
            // Create a temp file for including ...
            var tmp_cpp = made + "/" + file + ".cpp";
            var outFile = sys.io.File.write(tmp_cpp,false);
            outFile.writeString("#include <" + header + ".h>\n");
            outFile.close();

            args.push( tmp_cpp );
         }
         args.push(mPCHFilename + made_pch);
         args.push(mOutFlag + PathManager.combine(made, file + mExt));
      }
      else
      {
         Log.info("", 'Creating PCH directory "$dir"');
         args.push( "-o" );
         args.push(made_pch);
         args.push( inGroup.mPrecompiledHeaderDir + "/" + inGroup.mPrecompiledHeader + ".h" );
      }

      // Kept for the records of the objects compiled with it, which are
      //  outside the cache as it is
      var includes = dir + "/includes";
      var includesArgs = inGroup.isCached() ? null : getGroupIncludesArgs(inGroup.mCompilerFlags, includes);
      if (includesArgs!=null)
         args = includesArgs.concat(args);

      Log.info("Creating " + pch_name + "...", " - Precompile " + pch_name );
      var result = ProcessManager.runCommand("", mExe, args);
      if (includesArgs!=null)
         mPchIncludes = readIncludes(includes, dir + "/" + file + ".cpp");
      if (result!=0)
      {
         if (made!=dir)
            CompileCache.removeEntry(made);
         var goes = 10;
         for(attempt in 0...goes)
         {
            try {
               if (made==dir && FileSystem.exists(pch_name))
                  FileSystem.deleteFile(pch_name);
               break;
            }
            catch(error:Dynamic)
            {
               Log.warn('Error cleaning PCH file $pch_name: $error');
               if (attempt<goes-1)
                  Sys.sleep(0.25);
            }
         }
         Log.error("Could not create PCH");
         //throw "Error creating pch: " + result + " - build cancelled";
      }

      // The dates go into the directory made, so they move with the header.
      //  Only one in the cache has them, and that is never made in place
      if (dates!=null)
      {
         var datesName = made + "/" + file + ".dates";
         try { sys.io.File.saveContent(datesName, dates); }
         catch(e:Dynamic) { Log.v('Could not write $datesName: $e'); }
      }

      // A usable one there was made from the same header and flags by
      //  another build, and is kept. One with other dates is replaced
      if (made!=dir && !CompileCache.putInPlace(made, dir, usable, 30))
      {
         CompileCache.removeEntry(made);
         Log.error('Could not replace the precompiled header in "$dir", which another build has open');
      }

      if (mPCH == "msvc")
         return  PathManager.combine(dir, file + mExt);
      return null;
   }

   public function setPCH(inPCH:String)
   {
      mPCH = inPCH;
      createCompilerVersion();
      if (inPCH != null && ~/clang/i.match(mCompilerVersionString) && !BuildTool.isMsvcLlvm()) {
         mPCH = "clang";
      }
      switch (mPCH) {
         case "gcc":
            mPCHExt = ".h.gch";
            mPCHUse = "";
            mPCHFilename = "";
         case "clang":
            mPCHExt = ".h.pch";
            mPCHUse = "";
            mPCHFilename = "";
         case "msvc":
            mPCHExt = ".pch";
            mPCHCreate = "-Yc";
            mPCHUse = "-Yu";
            mPCHFilename = "/Fp";
         default:
            mPCH = null;
      }
   }

   public function initPrecompile(inDefault:String)
   {
      if (mPCH==null)
         setPCH(inDefault);
      return mPCH!=null;
   }

}
