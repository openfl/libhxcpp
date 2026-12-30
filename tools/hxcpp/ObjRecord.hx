import haxe.crypto.Md5;
import haxe.io.Path;
import sys.FileSystem;

#if haxe4
import sys.thread.Mutex;
#elseif neko
import neko.vm.Mutex;
#else
import cpp.vm.Mutex;
#end

// What a file read or listed as an input held when it was looked at
typedef InputInfo =
{
   var id:String;
   var path:String;
   var stamp:Float;
   var size:Int;
   var md5:String;
}

// An object outside the compile cache is named for its source alone, so its
//  name does not tell what it was compiled from. Its time did not either: a
//  header no depend named, a flag, another compiler, or a source replaced by
//  one with an older date left it as it was, and the program was linked from
//  it without a word. So each object keeps a record beside it of its command,
//  its compiler and every file it was compiled from, which the compiler names
//  where it can, and is compiled again when any of them differs.
//
// Most files of a program read the same headers with the same flags, so the
//  records hold ids, and what the ids stand for is kept once, in a list in
//  the object folder. A line is added to the list and never changed, as its
//  id is a hash of it. One cut short by a build that was stopped does not fit
//  its id, and is passed over, which has its objects compiled again.
class ObjRecord
{
   static inline var FORMAT = "1";
   static inline var LIST = "inputs.list";

   // The object is not known to be whole, or what it was made from
   static inline var UNFINISHED = "unfinished";

   static var mutex = new Mutex();
   static var listName:String = null;
   static var list:Map<String,String>;
   // What each input holds and whether it changed, looked at once for all the
   //  groups up to one that compiles something
   static var infos:Map<String,InputInfo>;
   static var checked:Map<String,String>;
   static var here:String;
   static var someMade = false;
   // The record of each object that is up to date or was compiled now
   static var records = new Map<String,String>();

   // Something was made that the groups after it can read
   public static function forget()
   {
      someMade = true;
   }

   // The groups are gone through one after another, each from its own folder
   public static function startGroup(inObjDir:String)
   {
      var folder = Path.addTrailingSlash(Path.normalize(Sys.getCwd()));
      var name = inObjDir + "/" + LIST;
      if (someMade || folder!=here || name!=listName)
      {
         someMade = false;
         infos = new Map<String,InputInfo>();
         checked = new Map<String,String>();
         here = folder;
      }
      if (name!=listName)
      {
         listName = name;
         list = new Map<String,String>();
         try
         {
            if (FileSystem.exists(name))
               for(line in sys.io.File.getContent(name).split("\n"))
               {
                  var space = line.indexOf(" ");
                  var id = line.substr(0,space);
                  if (space>0 && getId(line.substr(space+1))==id)
                     list.set(id, line.substr(space+1));
               }
         }
         catch(e:Dynamic) { }
      }
   }

   // Beside the object, unless its path is about as long as Windows takes
   static function getName(inObj:String):String
   {
      var name = inObj + ".in";
      return name.length<256 ? name : Path.directory(inObj) + "/" + Md5.encode(inObj).substr(0,8) + ".in";
   }

   // Before an object is made: until its record is written, it is not
   //  finished. Gives the time it starts, as the object folder tells it
   public static function start(inObj:String):Float
   {
      var name = getName(inObj);
      try
      {
         sys.io.File.saveContent(name, FORMAT + " " + UNFINISHED);
         return FileSystem.stat(name).mtime.getTime();
      }
      catch(e:Dynamic) { }
      return 0;
   }

   // inCommand: the compiler and what it was given. inInputs: the source and
   //  the depends that count. inRead: what the compiler says it read, or null
   public static function write(inObj:String, inStarted:Float, inCommand:Array<String>, inInputs:Array<String>, inRead:Array<String>)
   {
      try
      {
         var ids = new Array<String>();
         var seen = new Map<String,Bool>();
         for(input in (inRead==null ? inInputs : inInputs.concat(inRead)))
         {
            var path = fromHere(input);
            if (seen.exists(path))
               continue;
            seen.set(path,true);
            var info = getInfo(path);
            // Written while the object was compiled, before it was read or
            //  after: compiled again. In the second it started its time does
            //  not tell, and nor does one that is yet to come, as a file
            //  unpacked with another time zone's has: what it holds is
            //  compared each time
            var mark = info.stamp<inStarted ? "" :
                       info.stamp==inStarted || info.stamp>Date.now().getTime()+1000 ? "!" : "?";
            ids.push(mark + info.id);
         }
         var record = [ FORMAT, Std.string(FileSystem.stat(inObj).size), addToList(inCommand.join("\t")),
             Md5.encode(inInputs.join(";")) ];
         var content = record.concat(ids).join(" ");
         sys.io.File.saveContent(getName(inObj), content);
         keepRecord(inObj, content);
      }
      catch(e:Dynamic)
      {
         Log.v('Could not record what $inObj was compiled from: $e');
      }
   }

   // Why the object at inObj is to be compiled again, or null when what it
   //  was compiled from is all as it was
   public static function getChange(inObj:String, inCommand:Array<String>, inInputs:Array<String>):String
   {
      var content:String = null;
      var record:Array<String> = null;
      try
      {
         content = sys.io.File.getContent(getName(inObj));
         record = content.split(" ");
      }
      catch(e:Dynamic) { }

      if (record==null || record[0]!=FORMAT)
         return "there is no record of what they were compiled from";
      if (record[1]==UNFINISHED || record.length<4)
         return "the last build stopped before they were compiled";
      if (Std.string(FileSystem.stat(inObj).size)!=record[1])
         return "their objects are not as they were compiled";

      var command = inCommand.join("\t");
      if (getId(command)!=record[2])
         return describeCommand(list.get(record[2]), inCommand);
      if (Md5.encode(inInputs.join(";"))!=record[3])
         return "their depends changed";

      for(i in 4...record.length)
      {
         var id = record[i];
         var change = checked.get(id);
         if (change==null)
         {
            change = checkInput(id);
            checked.set(id,change);
         }
         if (change!="")
            return change;
      }
      keepRecord(inObj, content);
      return null;
   }

   static function keepRecord(inObj:String, inContent:String)
   {
      mutex.acquire();
      records.set(inObj, inContent);
      mutex.release();
   }

   // What the object at inObj was compiled from, for the link. Null for one
   //  that has no record
   public static function getRecord(inObj:String):String
   {
      return records.get(inObj);
   }

   // Cl.exe gives whole paths, in lower case
   public static function fromHere(inPath:String):String
   {
      var start = inPath.substr(0,here.length);
      return start==here || (BuildTool.isWindows && start.toLowerCase()==here.toLowerCase()) ?
         inPath.substr(here.length) : inPath;
   }

   static function checkInput(inId:String):String
   {
      var mark = inId.charAt(0);
      if (mark=="?" || mark=="!")
         inId = inId.substr(1);
      var line = list.get(inId);
      var parts = line==null ? null : line.split(" ");
      if (parts==null || parts.length<4)
         return "there is no record of what they were compiled from";
      var path = parts.slice(3).join(" ");
      if (mark=="?")
         return path + " changed while they were compiled";

      try
      {
         var stat = FileSystem.stat(path);
         if (Std.string(stat.size)!=parts[1])
            return path + " changed";
         // A date alone does not matter
         if ((mark=="!" || Std.string(stat.mtime.getTime())!=parts[0]) && getInfo(path).md5!=parts[2])
            return path + " changed";
      }
      catch(e:Dynamic)
      {
         return path + (FileSystem.exists(path) ? " could not be read" : " is gone");
      }
      return "";
   }

   // What differs between the last command and this one
   static function describeCommand(inLast:String, inCommand:Array<String>):String
   {
      if (inLast==null)
         return "the way they are compiled changed";
      var last = inLast.split("\t");
      if (last[0]!=inCommand[0])
         return "the compiler changed";
      var changes = new Array<String>();
      for(arg in inCommand)
         if (last.indexOf(arg)<0)
            changes.push(arg + " was added");
      for(arg in last)
         if (inCommand.indexOf(arg)<0)
            changes.push(arg + " was removed");
      if (changes.length==0)
         return "the order of the compiler flags changed";
      return "the compiler flags changed: " + changes.slice(0,3).join(", ") +
         (changes.length>3 ? " and " + (changes.length-3) + " more" : "");
   }

   static function getId(inLine:String):String
   {
      return Md5.encode(inLine).substr(0,12);
   }

   // Whether inPath is found by that name. Most files read the same headers,
   //  so the disk is asked once for each, when it is looked at for the records
   public static function canRead(inPath:String):Bool
   {
      try
      {
         getInfo(fromHere(inPath));
         return true;
      }
      catch(e:Dynamic) { }
      return false;
   }

   // Looked at before a group is compiled, or after the first of its files
   //  that reads it. One that changes in between is not what the record says,
   //  and so has its objects compiled again
   static function getInfo(inPath:String):InputInfo
   {
      mutex.acquire();
      var info = infos.get(inPath);
      mutex.release();
      if (info!=null)
         return info;

      var stat = FileSystem.stat(inPath);
      var stamp = stat.mtime.getTime();
      var md5 = Md5.make(sys.io.File.getBytes(inPath)).toHex();
      var id = addToList(Std.string(stamp) + " " + stat.size + " " + md5 + " " + inPath);
      info = { id:id, path:inPath, stamp:stamp, size:stat.size, md5:md5 };
      mutex.acquire();
      infos.set(inPath,info);
      mutex.release();
      return info;
   }

   static function addToList(inLine:String):String
   {
      var id = getId(inLine);
      mutex.acquire();
      if (!list.exists(id))
      {
         list.set(id,inLine);
         try
         {
            // Starts with a new line, as the last one can be cut short
            var file = sys.io.File.append(listName,true);
            file.writeString("\n" + id + " " + inLine);
            file.close();
         }
         catch(e:Dynamic)
         {
            Log.v('Could not write to $listName: $e');
         }
      }
      mutex.release();
      return id;
   }
}
