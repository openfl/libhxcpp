import haxe.io.Path;

@:build(BuildNative.run())
class Main {
 static function main() {
  var bin=Path.directory(Sys.programPath());
  var ndll=Path.join([bin,"../native/ndll"]);
  cpp.Lib.pushDllSearchPath(Path.join([ndll,"neko",cpp.Lib.getBinDirectory()]));
  cpp.Lib.pushDllSearchPath(Path.join([ndll,"hxcpp",cpp.Lib.getBinDirectory()]));

  // A Neko VM library's entry point needs the Neko VM: the fixture's ends the
  // process, so getting past the load at all shows it was not called
  var error=load("nekovm","probe",0);
  Sys.println("loading from a Neko VM library throws without calling its entry point: "+(error!=null));
  Sys.println("the error says the library is a Neko VM library: "+(error!=null && error.indexOf("is a Neko VM library")>=0));

  // The Neko VM library named shadowed comes first on the search path
  var shadowed:Dynamic=cpp.Lib.load("shadowed","shadowedPresent",1);
  Sys.println("the search goes on past a Neko VM library to an hxcpp one of the same name: "+(shadowed("value")=="value"));
  var entryCalls:Dynamic=cpp.Lib.load("shadowed","entryCalls",0);
  Sys.println("an hxcpp library's own entry point still runs once: "+(entryCalls()==1));

  // pathonly is only in onpath/sub. A relative search path is looked for from
  // the working folder, not along PATH, as LoadLibraryW does with any
  // relative path it is given
  var onpath=Path.join([ndll,"onpath"]);
  var separator=Sys.systemName()=="Windows" ? ";" : ":";
  var path=Sys.getEnv("PATH");
  Sys.putEnv("PATH",sys.FileSystem.absolutePath(onpath)+(path==null ? "" : separator+path));
  cpp.Lib.pushDllSearchPath("sub/");
  Sys.setCwd(bin);
  Sys.println("a relative search path is not looked for along PATH: "+(load("pathonly","pathPresent",1)!=null));
  Sys.setCwd(onpath);
  var present:Dynamic=cpp.Lib.load("pathonly","pathPresent",1);
  Sys.println("a relative search path is looked for from the working folder: "+(present("value")=="value"));
 }

 // The error a load throws, or null if it loads
 static function load(lib:String,prim:String,args:Int):String {
  try {
   cpp.Lib.load(lib,prim,args);
   return null;
  } catch(e:Dynamic) {
   return Std.string(e);
  }
 }
}
