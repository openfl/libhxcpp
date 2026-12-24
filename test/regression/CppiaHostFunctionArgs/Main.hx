// A host built with -D scriptable and libhxcpp has the class hxcpp.FunctionArgs
// though nothing in it names the class, so a script that looks it up by name can
// use it. No host had it: Haxe compiles only the classes a build names. The small
// host removes what it does not use, and must keep this. The plain program is not
// scriptable and gets nothing added.
function main() {
	final dir = haxe.io.Path.directory(Sys.programPath());
	final script = haxe.io.Path.join([dir, "script.cppia"]);
	for (jit in [false, true]) {
		Sys.println(jit ? "-- script, JIT on" : "-- script, JIT off");
		cpp.cppia.Host.enableJit(jit);
		try {
			cpp.cppia.Host.runFile(script);
		} catch (e:Dynamic) {
			Sys.println("error: " + e);
		}
	}
	final exe = Sys.systemName() == "Windows" ? "Small.exe" : "Small";
	for (name in ["small", "plain"]) {
		final process = new sys.io.Process(haxe.io.Path.join([dir, name, exe]), []);
		final said = StringTools.trim(process.stdout.readAll().toString());
		final code = process.exitCode();
		process.close();
		Sys.println('-- $name: $said, exit code $code');
	}
}
