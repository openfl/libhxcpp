import sys.FileSystem;
import haxe.io.Path;

class CompileCache
{
   public static var hasCache = false;
   public static var compileCache:String;

   // Builds that share the cache can make the same entry at the same time,
   //  or read one while another build writes it. So an entry is made under a
   //  name of the build's own and moved to its name in one step
   static var tempTag:String = null;
   static var tempCount = 0;

   // A name of this build's own beside inName, keeping inName's extension
   public static function getTempName(inName:String, inKind:String = "tmp")
   {
      if (tempTag==null)
         tempTag = haxe.crypto.Md5.encode(Sys.getCwd() + " " + Sys.time() + " " + Math.random() + " " + Sys.args().join(" ")).substr(0,8);
      var ext = Path.extension(inName);
      var dotExt = ext=="" ? "" : "." + ext;
      return inName.substr(0, inName.length - dotExt.length) + "." + inKind + "-" + tempTag + "-" + (tempCount++) + dotExt;
   }

   // Whether a build made inPath, or the directory it is in, under a name of
   //  its own and has yet to move it to its name
   static function isBeingMade(inPath:String)
   {
      return ~/\.tmp-[0-9a-f]{8}-[0-9]+/.match(inPath);
   }

   public static function tryRename(inFrom:String, inTo:String)
   {
      try
      {
         FileSystem.rename(inFrom, inTo);
         return true;
      }
      catch(e:Dynamic) { }
      return false;
   }

   // Removes a file, or a directory and what is in it, as far as it can
   public static function removeEntry(inPath:String)
   {
      try
      {
         if (FileSystem.isDirectory(inPath))
         {
            for(item in FileSystem.readDirectory(inPath))
               removeEntry(inPath + "/" + item);
            FileSystem.deleteDirectory(inPath);
         }
         else
            FileSystem.deleteFile(inPath);
      }
      catch(e:Dynamic) { }
   }

   // Moves inMade, a file or directory this build made beside inName, to
   //  inName in one step. Windows renames onto nothing that is there, and
   //  POSIX onto no directory with files in it. So when inName is there and
   //  inUsable says it will do, another build made the same entry first, and
   //  this one is dropped. An older one is moved aside and removed, trying
   //  for inSeconds while another build has it open, as Windows renames no
   //  file that is open. Returns false when the older one stays
   public static function putInPlace(inMade:String, inName:String, inUsable:Void->Bool, inSeconds:Float):Bool
   {
      var giveUp = Sys.time() + inSeconds;
      while(true)
      {
         if (tryRename(inMade, inName))
            return true;
         if (FileSystem.exists(inName) && inUsable())
         {
            removeEntry(inMade);
            return true;
         }
         var old = getTempName(inName, "old");
         if (tryRename(inName, old))
         {
            if (tryRename(inMade, inName))
            {
               removeEntry(old);
               return true;
            }
            removeEntry(old);
            continue;
         }
         if (Sys.time() >= giveUp)
            return false;
         Sys.sleep(0.1);
      }
   }


   public static function init(inDefines:Map<String, String>) : Bool
   {
      compileCache = "";
      hasCache = false;

      if (inDefines.exists("HXCPP_COMPILE_CACHE"))
      {
         compileCache = inDefines.get("HXCPP_COMPILE_CACHE");
         compileCache = compileCache.split("\\").join("/");
         // Don't get upset by trailing slash
         while(compileCache.length>1)
         {
            var l = compileCache.length;
            var last = compileCache.substr(l-1);
            if (last=="/")
               compileCache = compileCache.substr(0,l-1);
            else
               break;
         }

         if (!FileSystem.exists(compileCache))
         {
            try{
               PathManager.mkdir(compileCache);
            }
            catch(e:Dynamic)
            {
               Log.error("Could not create compiler cache directory \"" + compileCache + "\"");
            }
         }

         if (FileSystem.exists(compileCache) && FileSystem.isDirectory(compileCache))
         {
            hasCache = true;
         }
         else
         {
            Log.error("Could not find compiler cache \"" + compileCache + "\"");
            //throw "Could not find compiler cache: " + compileCache;
         }
      }


      if (hasCache)
      {
         Log.info("", "\x1b[33;1mUsing compiler cache: " + compileCache + "\x1b[0m");
      }

      return hasCache;
   }


/*
   public static function getPchCacheName(inProject:String,hash:String,header:String, inExt:String)
   {
      var dir = compileCache + "/" + inProject + "/pch" + hash.substr(0,8);
      try
      {
         if (!FileSystem.exists(dir))
            PathManager.mkdir(dir);
      } catch(e:Dynamic) { }
      return dir + "/" + header + inExt;
   }
*/

   // The directory is made by Compiler.precompile, under a name of its own
   //  and then moved here whole
   public static function getPchDir(inProject:String,hash:String)
   {
      return compileCache + "/" + inProject + "/pch" + hash.substr(0,8);
   }

   public static function getCacheName(inProject:String,hash:String,inExt:String)
   {
      var dir = compileCache + "/" + inProject + "/" + hash.substr(0,2);
      try
      {
         if (!FileSystem.exists(dir))
            PathManager.mkdir(dir);
      } catch(e:Dynamic) { }
      return dir + "/" + hash.substr(2) + inExt;
   }

   // Sizing the cache stats every file in it, which took seconds once it held
   //  tens of thousands, and ran before every build, even one with nothing to
   //  compile (libhxcpp #473). Once in ten minutes keeps it near its limit
   public static function dueForTrim():Bool
   {
      var stamp = compileCache + "/.trimmed";
      try
      {
         if (FileSystem.exists(stamp) && Date.now().getTime() - FileSystem.stat(stamp).mtime.getTime() < 10 * 60 * 1000.0)
            return false;
         sys.io.File.saveContent(stamp, "");
      }
      catch(e:Dynamic) { }
      return true;
   }

   // Trimming keeps what builds use, but reusing an entry leaves it as it
   //  was: an object up to date in the cache is linked from there, and
   //  Windows does not update access times. Changing an object's date would
   //  relink every build. So each target lists here the entries its last
   //  build used, and the list's date is when it used them
   static inline var USE_DIR = ".used";

   // What the directory of a cached precompiled header's source adds to the
   //  header's own directory (Compiler.getCachedPchSource)
   public static inline var PCH_SOURCE = "-src";

   public static function recordUse(inTarget:String, inEntries:Array<String>)
   {
      if (!hasCache)
         return;
      var prefix = compileCache + "/";
      var seen = new Map<String,Bool>();
      var names = new Array<String>();
      for(entry in inEntries)
      {
         entry = entry.split("\\").join("/");
         if (!StringTools.startsWith(entry, prefix))
            continue;
         var parts = entry.substr(prefix.length).split("/");
         if (parts.length<2)
            continue;
         // A precompiled header's directory is used as a whole
         var name = parts[1].substr(0,3)=="pch" ? parts[0] + "/" + parts[1] : parts.join("/");
         if (!seen.exists(name))
         {
            seen.set(name,true);
            names.push(name);
         }
      }
      names.sort(Reflect.compare);
      var content = names.join("\n");
      var dir = compileCache + "/" + USE_DIR;
      var record = dir + "/" + haxe.crypto.Md5.encode(inTarget);
      try
      {
         // The same entries recorded within the hour is near enough
         if (FileSystem.exists(record) && Date.now().getTime() - FileSystem.stat(record).mtime.getTime() < 3600 * 1000.0 &&
               sys.io.File.getContent(record)==content)
            return;
         if (!FileSystem.exists(dir))
            PathManager.mkdir(dir);
         sys.io.File.saveContent(record, content);
      }
      catch(e:Dynamic)
      {
         Log.v('Could not record the cache entries used in $record: $e');
      }
   }

   // When each entry was last used, as far as the records tell
   static function readUse(ioRecords:Array<{ filename:String, time:Float }>)
   {
      var used = new Map<String,Float>();
      var dir = compileCache + "/" + USE_DIR;
      if (!FileSystem.exists(dir) || !FileSystem.isDirectory(dir))
         return used;
      for(file in FileSystem.readDirectory(dir))
      {
         var filename = dir + "/" + file;
         try
         {
            var time = FileSystem.stat(filename).mtime.getTime();
            ioRecords.push( { filename:filename, time:time } );
            for(name in sys.io.File.getContent(filename).split("\n"))
               if (name!="" && (!used.exists(name) || used.get(name)<time))
                  used.set(name, time);
         }
         catch(e:Dynamic) { }
      }
      return used;
   }

   // An MSVC object links only with the precompiled header it was compiled
   //  with (Compiler.needsItsPch), and its name ends with that header's
   //  directory. So a header counts as used whenever one of its objects is,
   //  and is not trimmed before them
   static function addPchUse(ioUsed:Map<String,Float>, inProject:String, inDir:String, inFile:String, inTime:Float)
   {
      var at = inFile.indexOf("-pch");
      if (inDir.length!=2 || at<0)
         return;
      // As getPchDir names it
      var name = inProject + "/" + inFile.substr(at+1, 11);
      if (!ioUsed.exists(name) || ioUsed.get(name)<inTime)
         ioUsed.set(name, inTime);
   }

   // When a file in the cache was last used: its own dates, or the last record
   //  that lists it. A precompiled header's directory is recorded as a whole,
   //  and its source's directory is used when it is. No build uses a
   //  file by the temporary name it is made under, so only writing one counts:
   //  a virus scan or a search index can read one left behind
   static function lastUse(inUsed:Map<String,Float>, inProject:String, inDir:String, inFile:String, inInfo:sys.FileStat)
   {
      if (isBeingMade(inDir + "/" + inFile))
         return inInfo.mtime.getTime();
      var time = inInfo.atime==null ? inInfo.mtime.getTime() : Math.max(inInfo.atime.getTime(),inInfo.mtime.getTime());
      var name = inProject + "/" + inDir + "/" + inFile;
      if (inDir.substr(0,3)=="pch")
         name = inProject + "/" + (StringTools.endsWith(inDir,PCH_SOURCE) ? inDir.substr(0,inDir.length-PCH_SOURCE.length) : inDir);
      return inUsed.exists(name) ? Math.max(time, inUsed.get(name)) : time;
   }

   static function tryDelete(inFilename:String)
   {
      try
      {
         FileSystem.deleteFile(inFilename);
         return true;
      }
      catch(e:Dynamic)
      {
         Log.warn('Could not delete $inFilename');
      }
      return false;
   }

   // Trims the cache to what was used in the last inDays, or to the inMB used
   //  last, or with neither removes everything.
   // Other builds can use the cache meanwhile. One makes a directory, or finds
   //  it there, before its compiler writes in it, so an empty directory can be
   //  one a build is about to write to, and trimming removes none: the
   //  compiler then failed to open its output (C1083). What a build is still
   //  making is not trimmed to a size either, unless it was left behind a day
   //  ago. Only removing everything, which has to be asked for, does both
   public static function clear(inDays:Int,inMB:Int,inLogInfo:Bool,inProject:String)
   {
      try
      {
        var projects = FileSystem.readDirectory(compileCache);
        var deleted = 0;
        var total = 0;
        var t0 = haxe.Timer.stamp();
        var tooOld = Date.now().getTime() - inDays * 24 * 3600 * 1000.0;
        var abandoned = Date.now().getTime() - 24 * 3600 * 1000.0;
        var removeAll = inDays<=0 && inMB<=0;
        var sizeKB:Float = 0;
        var makingKB:Float = 0;
        var fileInfo:Array<{ project:String, dir:String, file:String, filename:String, info:sys.FileStat, time:Float }> = [];
        var records = [];
        var used = readUse(records);

        for(project in projects)
        {
           if (inProject!=null && inProject!=project)
              continue;
           // Not the use records, nor the time of the last trim
           if (project.substr(0,1)==".")
              continue;
           var projectHasDirs = false;
           var projDir = compileCache + "/" + project;
           if(!FileSystem.isDirectory(projDir))
               continue;
           var dirs = FileSystem.readDirectory(projDir);
           for(dir in dirs)
           {
              var path = projDir + "/" + dir;
              // Another build can move or remove what was listed at any time
              var isDir = try FileSystem.isDirectory(path) catch(e:Dynamic) continue;
              if(!isDir) {
                  FileSystem.deleteFile(path);
                  continue;
              }
              if (dir.length!=2 && dir!="lib" && dir.substr(0,3)!="pch" )
              {
                 Log.warn('bad cache name "$dir" found - try manually clearing');
                 continue;
              }
              var dirFiles = try FileSystem.readDirectory(path) catch(e:Dynamic) continue;
              var allDeleted = true;
              for(file in dirFiles)
              {
                 total++;
                 var filename = path + "/" + file;
                 if (removeAll)
                 {
                    if (tryDelete(filename))
                       deleted++;
                 }
                 else
                 {
                    var info = try FileSystem.stat(filename) catch(e:Dynamic) continue;
                    var time = lastUse(used, project, dir, file, info);
                    addPchUse(used, project, dir, file, time);
                    sizeKB += info.size/1024;
                    if (time<abandoned || !isBeingMade(dir + "/" + file))
                       fileInfo.push( { project:project, dir:dir, file:file, filename:filename, info:info, time:time } );
                    else
                       makingKB += info.size/1024;
                    allDeleted = false;
                 }
              }
              if (allDeleted && removeAll)
              {
                 try
                 {
                    FileSystem.deleteDirectory(path);
                 }
                 catch(e:Dynamic)
                 {
                    Log.warn('Could not delete directory $path');
                 }
              }
              else
                 projectHasDirs = true;
           }
           if (!projectHasDirs && removeAll)
           {
              try
              {
                 FileSystem.deleteDirectory(projDir);
              }
              catch(e:Dynamic)
              {
                Log.warn('Could not delete directory $projDir');
              }
           }
        }
          
        // A header's use is known once all its objects have been seen
        for(info in fileInfo)
           if (info.dir.substr(0,3)=="pch")
              info.time = lastUse(used, info.project, info.dir, info.file, info.info);

        // A record older than every entry kept keeps nothing. Trimming one
        //  project leaves the records, which list others' entries too
        var recordsBefore:Null<Float> = inDays>0 ? tooOld : null;
        if (inDays>0)
        {
           for(info in fileInfo)
              if (info.time<tooOld && tryDelete(info.filename))
                 deleted++;
        }
        else if (inMB*1024<sizeKB)
        {
           // Newest first, and a precompiled header before what was used when
           //  it was, as its last object: where the size cuts off, no object
           //  is left without its header
           var order = function(dir:String) return dir.substr(0,3)=="pch" ? 0 : 1;
           fileInfo.sort( function(a,b) return a.time!=b.time ? (a.time > b.time ? -1 : 1) : order(a.dir) - order(b.dir) );
           var keepKB:Float = inMB*1024 - makingKB;
           for(info in fileInfo)
           {
              if (keepKB>0)
              {
                 sizeKB -= info.info.size/1024;
                 keepKB -= info.info.size/1024;
              }
              else
              {
                 if (recordsBefore==null && inProject==null)
                    recordsBefore = info.time;
                 if (tryDelete(info.filename))
                    deleted++;
              }
           }
        }
        if (removeAll && inProject==null)
           recordsBefore = Math.POSITIVE_INFINITY;
        if (recordsBefore!=null)
           for(record in records)
              if (record.time<recordsBefore)
                 try { FileSystem.deleteFile(record.filename); } catch(e:Dynamic) { }

        var t = haxe.Timer.stamp()-t0;
        var projString = inProject==null ? "" : ' from project $inProject';
        var message = inMB > 0 ?
             'Cache: removed $deleted/$total files$projString, leaving ' + Std.int(sizeKB/1024) + 'MB, in $t seconds' :
             'Cache: removed $deleted/$total files$projString in $t seconds';
        if (inLogInfo)
           Log.info(message);
        else
           Log.v(message);
      }
      catch(error:Dynamic)
      {
         Log.warn("Error cleaning cache: " + error);
      }

   }

   public static function list(inDetails:Bool,inProject:String)
   {
      try
      {
        Sys.println('Cache Directory: $compileCache');
        var t0 = haxe.Timer.stamp();
        var files = new Array<String>();
        var projects = FileSystem.readDirectory(compileCache);
        var size = 0.0;
        var count = 0;
        var used = inDetails ? readUse([]) : null;

        for(project in projects)
        {
           if (inProject!=null && inProject!=project)
              continue;
           if (project.substr(0,1)==".")
              continue;
           var projSize = size;
           var projCount = count;
           var projDir = compileCache + "/" + project;
           if(!FileSystem.isDirectory(projDir))
               continue;
           var dirs = FileSystem.readDirectory(projDir);
           if (inDetails)
              for(dir in dirs)
                 if (dir.length==2 && FileSystem.isDirectory(projDir + "/" + dir))
                    for(file in FileSystem.readDirectory(projDir + "/" + dir))
                       addPchUse(used, project, dir, file, lastUse(used, project, dir, file, FileSystem.stat(projDir + "/" + dir + "/" + file)));
           for(dir in dirs)
           {
              var path = projDir + "/" + dir;
              if(!FileSystem.isDirectory(path))
                  continue;
              var dirFiles = FileSystem.readDirectory(path);
              for(file in dirFiles)
              {
                 var filename = path + "/" + file;
                 var info = FileSystem.stat(filename);
                 if (inDetails)
                 {
                    // Last used, as trimming takes it
                    var time = lastUse(used, project, dir, file, info);
                    Sys.println('$filename : ${info.size} bytes, ${Date.fromTime(time)}');
                 }
                 count++;
                 size += info.size;
              }
              //files = files.concat(dirFiles);
           }
           projSize = Std.int( (size - projSize)/1024 );
           projCount = count - projCount;
           Sys.println('Project $project\t: ${projSize}k in $projCount files');
        }

        var k = Std.int(size/1024);
        var t = haxe.Timer.stamp()-t0;
        var projString = inProject==null ? "" : ' in project $inProject';
        Sys.println('Found: ${k}k in $count files$projString in $t seconds');
      }
      catch(error:Dynamic)
      {
         Log.warn("Error accessing cache: " + error);
      }
   }


}


