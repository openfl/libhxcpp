import haxe.io.Path;
import sys.FileSystem;
import haxe.crypto.Md5;

using StringTools;

class Linker
{
   public var mExe:String;
   public var mFlags:Array<String>;
   public var mOutFlag:String;
   public var mExt:String;
   public var mNamePrefix:String;
   public var mLibDir:String;
   public var mRanLib:String;
   public var mFromFile:String;
   public var mFromFileNeedsQuotes:Bool;
   public var mLibs:Array<String>;
   public var mExpandArchives:Bool;
   public var mRecreate:Bool;
   public var mLastOutName:String;
   // The record of the last link this call made, or null when it linked nothing
   public var mLastHashFile:String;
   // The record of what the last output is linked from, linked this call or not
   public var mLastHashName:String;
   public var mAddLibPath:String;

   public function new(inExe:String)
   {
      mFlags = [];
      mOutFlag = "-o";
      mAddLibPath = "-L";
      mExe = inExe;
      mNamePrefix = "";
      mLibDir = "";
      mRanLib = "";
      mExpandArchives = false;
      // Default to on...
      mFromFile = "@";
      mFromFileNeedsQuotes = true;
      mLibs = [];
      mRecreate = false;
   }

   // An input with the output's time is added to inTied, for SameSecond
   function isOutOfDate(inName:String, inObjs:Array<String>, ?inTied:Array<String>)
   {
      if (!FileSystem.exists(inName))
         return true;
      var stamp = FileSystem.stat(inName).mtime.getTime();
      for(obj in inObjs)
      {
         if (!FileSystem.exists(obj))
         {
            Log.error("Could not find \"" + obj + "\" required by \"" + inName + "\"");
            //throw "Could not find " + obj + " required by " + inName;
         }
         var obj_stamp = FileSystem.stat(obj).mtime.getTime();
         if (obj_stamp > stamp)
            return true;
         if (obj_stamp == stamp && inTied!=null)
            inTied.push(obj);
      }
      return false;
   }

   // What tells that a file a link reads took another's place, whichever is
   //  newer: a library of another version can be older than the program, as can
   //  an object compiled after the clock was set back. That is an object's
   //  record of what it was compiled from, and any other's date and size. A
   //  file in the cache is named by what it holds, and its name was compared
   static function getStamps(inFiles:Array<String>):String
   {
      var stamps = new Array<String>();
      for(file in inFiles)
      {
         if (CompileCache.hasCache && StringTools.startsWith(file, CompileCache.compileCache + "/"))
            continue;
         var record = ObjRecord.getRecord(file);
         if (record!=null)
         {
            stamps.push(record);
            continue;
         }
         try
         {
            var stat = FileSystem.stat(file);
            stamps.push(stat.mtime.getTime() + " " + stat.size);
         }
         catch(e:Dynamic)
         {
            stamps.push("none");
         }
      }
      return Md5.encode(stamps.join(";"));
   }

   function getSimpleFilename(inTarget:Target)
   {
      var ext = inTarget.getExt(mExt);
      // Remove arch from ext ...
      var idx = ext.indexOf('.');
      if (idx>0)
         ext = ext.substr(idx);

      return mNamePrefix + inTarget.mOutput + ext;
   }
   public function getUnstrippedFilename(inObjDir, inTarget:Target)
   {
      if (inTarget.mFullUnstrippedName!=null)
      {
         PathManager.mkdir( inTarget.mFullUnstrippedName, true );
         return inTarget.mFullUnstrippedName;
      }
      return inObjDir + "/" + getSimpleFilename(inTarget);
   }

   // A library in the compile cache is shared by every build that uses the
   //  cache, at the same time too, and a build with other defines compiles
   //  other objects for it. Named by its objects, whose names hash their
   //  sources, flags and compiler, and by how it is linked, each build links
   //  a library of its own, and builds with the same objects share one
   function getCacheKey(inTarget:Target, inObjs:Array<String>)
   {
      return Md5.encode(mExe + "|" + mFlags.concat(inTarget.mFlags).join(" ") + "|" +
            inTarget.mAutoLibs.concat(inTarget.mLibs).concat(mLibs).join(";") + "|" +
            inObjs.join(";")).substr(0,16);
   }

   // Moves inMade, a library this build linked, to inName in one step, so no
   //  build links one half written, and returns the library to link. A
   //  library there that is up to date was linked from the same objects by
   //  another build, which put it there first; one older than the objects,
   //  which were compiled again since, is replaced. While another link has
   //  the old one open, this build links its own, and a later build replaces
   //  it
   function putInPlace(inMade:String, inName:String, inObjs:Array<String>)
   {
      if (CompileCache.putInPlace(inMade, inName, function() return !isOutOfDate(inName, inObjs), 0))
         return inName;
      if (!FileSystem.exists(inName))
         Log.error("Could not move \"" + inMade + "\" to \"" + inName + "\"");
      Log.info("", " - \x1b[1mLinking this build's own copy, as another link has the old library open:\x1b[0m " + inMade);
      Tools.addOnExitHook(function(_) try { FileSystem.deleteFile(inMade); } catch(e:Dynamic) { } );
      return inMade;
   }

   public function link(inTarget:Target,inObjs:Array<String>,inCompiler:Compiler,extraDeps:Array<String> )
   {
      var ext = inTarget.getExt(mExt);
      var output = inTarget.mOutput;
      if (inTarget.mInCache)
         output += "_" + getCacheKey(inTarget, inObjs);
      var file_name = mNamePrefix + output + ext;

      var tmpDir = inCompiler.mObjDir;

      try
      {
         PathManager.mkdir(inTarget.mOutputDir);
      }
      catch (e:Dynamic)
      {
         Log.error("Unable to create output directory \"" + inTarget.mOutputDir + "\"");
         //throw "Unable to create output directory " + inTarget.mOutputDir;
      }

      var out_name = Path.normalize(PathManager.combine( inTarget.mBuildDir, inTarget.mOutputDir + file_name));
      var hashFile = out_name + ".hash";
      if (inTarget.mFullOutputName!=null)
      {
         PathManager.mkdir( inTarget.mFullOutputName, true );
         out_name = inTarget.mFullOutputName;
      }

      mLastOutName = out_name;
      mLastHashFile = null;
      mLastHashName = hashFile;

      var lastLib = "";
      var libs = new Array<String>();
      for(l in inTarget.mAutoLibs)
         if (l!=lastLib)
         {
            libs.push(l);
            lastLib = l;
         }

      for(l in inTarget.mLibs)
         if (l!=lastLib)
         {
            libs.push(l);
            lastLib = l;
         }

      for(l in mLibs)
         if (l!=lastLib)
         {
            libs.push(l);
            lastLib = l;
         }

      var v18Added = false;
      var isOutOfDateLibs = false;

      // The objects, and what the command does with them: a flag or library
      //  added or removed relinks, as a changed object does
      var md5 = Md5.encode(inObjs.join(";") + "|" + mFlags.concat(inTarget.mFlags).join(" ") + "|" +
            libs.join(";") + "|" + inTarget.mLibPaths.join(";"));
      // The record of the last link: this, what getStamps gave, then a line
      //  for each input that had the output's time (SameSecond)
      var record = FileSystem.exists(hashFile) ? sys.io.File.getContent(hashFile).split("\n") : null;
      if (record==null || record[0]!=md5)
         isOutOfDateLibs = true;
      // A library in the cache is named by its objects, so one with an
      //  object's time is of that object
      var tied = inTarget.mInCache ? null : new Array<String>();
      var libFiles = new Array<String>();

      for(i in 0...libs.length)
      {
         var lib = libs[i];
         var parts = lib.split("{MSVC_VER}");
         if (parts.length==2)
         {
            var ver = "";
            if (BuildTool.isMsvc())
            {
               var current = parts[0] + "-" + BuildTool.getMsvcVer() + parts[1];
               if (FileSystem.exists(current))
               {
                  Log.info("", " - \x1b[1mUsing current compiler library:\x1b[0m " + current);
                  libs[i]=current;
               }
               else
               {
                  Log.error("Could not find compatible library for " + lib + ", " + current + " does not exist");
               }
            }
            else
               libs[i] = parts[0] + parts[1];
         }

         if (FileSystem.exists(libs[i]))
            libFiles.push(libs[i]);
         if (!isOutOfDateLibs)
         {
            var lib = libs[i];
            if (FileSystem.exists(lib))
               isOutOfDateLibs = isOutOfDate(out_name,[lib],tied);
         }

         if (BuildTool.isMingw())
         {
            var libMatch = ~/^([a-zA-Z0-9_]+).lib$/;
            if (libMatch.match(libs[i]))
               libs[i] = "-l" + libMatch.matched(1);
         }

      }

      var stamps = inTarget.mInCache ? null : getStamps(inObjs.concat(libFiles).concat(inTarget.mDepends));

      if (isOutOfDateLibs || isOutOfDate(out_name,inObjs,tied) || isOutOfDate(out_name,inTarget.mDepends,tied) ||
            isOutOfDate(out_name,extraDeps,tied) || (tied!=null && !SameSecond.holds(record, tied)) ||
            (stamps!=null && record[1]!=stamps) )
      {
         var args = new Array<String>();
         var out = mOutFlag;
         if (out.substr(-1)==" ")
         {
            args.push(out.substr(0,out.length-1));
            out = "";
         }
         // A library in the cache is made under a name of this build's own,
         //  then moved to its name whole
         var made = inTarget.mInCache ? CompileCache.getTempName(out_name) : out_name;
         // Build in temp dir, and then move out so all the crap windows
         //  creates stays out of the way
         if (mLibDir!="")
         {
            PathManager.mkdir(mLibDir);
            args.push(out + mLibDir + "/" + file_name);
         }
         else
         {
            if (mRecreate && FileSystem.exists(made))
            {
               Log.info("\x1b[1mClean: \x1b[0m" + made);
               FileSystem.deleteFile(made);
            }
            args.push(out + made);
         }

         args = args.concat(mFlags).concat(inTarget.mFlags);

         var objs = inObjs.copy();

         if (mExpandArchives)
         {
            var isArchive = ~/\.a$/;
            var libArgs = new Array<String>();
            for(lib in libs)
            {
               if (isArchive.match(lib))
               {
                  var libName = Path.withoutDirectory(lib);
                  var libObjs = ProcessManager.readStdout(mExe, ["t", lib ]);
                  var objDir = tmpDir + "/" + libName + ".unpack";
                  PathManager.mkdir(objDir);
                  ProcessManager.runCommand (objDir, mExe, ["x", lib], true, true, false, " - Unpack : " + lib);
                  for(obj in libObjs)
                     objs.push( objDir+"/"+obj );
               }
               else
                  libArgs.push(lib);
            }
            libs = libArgs;
         }

         var here = Path.normalize(Sys.getCwd()) + "/";
         var hereLen = here.length;
         for(oid in 0...objs.length)
         {
            var obj = Path.normalize( objs[oid] );
            if (obj.startsWith(here))
               objs[oid] = obj.substr(hereLen);
         }

         // Place list of obj files in a file called "all_objs"
         // In some situations with the compile cache, we might have an empty list
         if (mFromFile!="" && objs.length!=0)
         {
            PathManager.mkdir(tmpDir);
            var fname = tmpDir + "/all_objs";

            var local = Path.normalize(fname);
            if (local.startsWith(here))
               fname = local.substr(hereLen);

            var fout = sys.io.File.write(fname,false);
            if (mFromFileNeedsQuotes)
            {
               for(obj in objs)
                  fout.writeString('"' + obj + '"\n');
            }
            else
            {
               for(obj in objs)
                  fout.writeString(obj + '\n');
            }
            fout.close();
            var parts = mFromFile.split(" ");
            var last = parts.pop();
            args = args.concat(parts);
            args.push(last + fname );
         }
         else
            args = args.concat(objs);

         for(libpath in inTarget.mLibPaths)
         {
            var path = Path.normalize(libpath);
            if (path.startsWith(here))
               path = path.substr(hereLen);
            args.push( mAddLibPath + path );
         }

         args = args.concat(libs);

         // Until this link is done there is no record of one, so a build that
         //  is stopped in it links again, where the part it wrote was newer
         //  than the objects and was kept
         if (FileSystem.exists(hashFile))
            try { FileSystem.deleteFile(hashFile); } catch(e:Dynamic) { }

         var lib_name = mLibDir!="" ? mLibDir+"/"+file_name : made;
         var result = ProcessManager.runCommand("", mExe, args, true, true, false,
             "\x1b[1mLink: \x1b[0m" + (mLibDir!="" ? lib_name : out_name));
         if (result!=0)
         {
            if (made!=out_name)
               try { FileSystem.deleteFile(made); } catch(e:Dynamic) { }
            Tools.exit(result);
            //throw "Error : " + result + " - build cancelled";
         }

         if (mRanLib!="")
         {
            args = [lib_name];
            var result = ProcessManager.runCommand("", mRanLib, args, true, true, false, "\x1b[1mRanlib:\x1b[0m " + lib_name);
            if (result!=0)
            {
               Tools.exit(result);
               //throw "Error : " + result + " - build cancelled";
            }
         }

         if (mLibDir!="")
         {
            Log.info("\x1b[1mMove file: \x1b[0m" + mLibDir+"/"+file_name + " to " + out_name);
            sys.io.File.copy( mLibDir+"/"+file_name, made );
            FileSystem.deleteFile( mLibDir+"/"+file_name );
         }
         if (made!=out_name)
            mLastOutName = putInPlace(made, out_name, inObjs);

         var lines = [md5];
         if (!inTarget.mInCache)
            lines = lines.concat([stamps]).concat(SameSecond.record(out_name,
               inObjs.concat(libFiles).concat(inTarget.mDepends).concat(extraDeps)));
         sys.io.File.saveContent(hashFile,lines.join("\n"));
         mLastHashFile = hashFile;
         return out_name;
      }

      return "";
   }
}
