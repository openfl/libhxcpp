import haxe.crypto.Md5;
import sys.FileSystem;

// File times are read to the second: Neko's stat gives whole seconds, and so
//  does the runtime's on Windows. An input with the time of what was made from
//  it may have been written before it was read, or after it, in that second,
//  as a source saved again just after its object was compiled is. Taken as
//  older, as it was, the change was not compiled, or not linked. Taken as
//  newer, a build with nothing changed would do again any step that ended in
//  the second its input was written, as the link of a small program after its
//  last object often does. So when an input has the time of the output made
//  from it, the output keeps a record of what the input held, and the input
//  is newer when it holds something else. Without a record, it is newer.
//  A link keeps its in its .hash file. What an object was compiled from is
//  compared whole (ObjRecord).
class SameSecond
{
   // A line for each of inInputs with the time of inOutput, made just now.
   //  One that cannot be read is left out, so it is taken as newer
   public static function record(inOutput:String, inInputs:Array<String>):Array<String>
   {
      var lines = new Array<String>();
      try
      {
         var stamp = FileSystem.stat(inOutput).mtime.getTime();
         for(input in inInputs)
         {
            try
            {
               if (FileSystem.exists(input) && FileSystem.stat(input).mtime.getTime()==stamp)
                  lines.push(line(input));
            }
            catch(e:Dynamic) { }
         }
      }
      catch(e:Dynamic) { }
      return lines;
   }

   // Whether each of inTied, the inputs with their output's time, holds what
   //  it held when the output was made, as inRecord says. One written after
   //  it, or by another build, is not in the record
   public static function holds(inRecord:Array<String>, inTied:Array<String>):Bool
   {
      if (inTied.length==0)
         return true;
      if (inRecord==null)
         return false;
      try
      {
         for(input in inTied)
            if (inRecord.indexOf(line(input))<0)
               return false;
      }
      catch(e:Dynamic)
      {
         return false;
      }
      return true;
   }

   static function line(inName:String)
   {
      return Md5.make(sys.io.File.getBytes(inName)).toHex() + " " + inName;
   }
}
