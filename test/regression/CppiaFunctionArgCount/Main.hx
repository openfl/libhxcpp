// hxcpp.FunctionArgs.count gives the number of parameters a function value
// declares, and -1 where that cannot be known. The same cases run as compiled
// code, then as a script with the JIT off and on, and print the same lines.
function main() {
	Sys.println("-- compiled");
	Cases.Run.run();
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [false, true]) {
		Sys.println(jit ? "-- script, JIT on" : "-- script, JIT off");
		cpp.cppia.Host.enableJit(jit);
		try {
			cpp.cppia.Host.runFile(script);
		} catch (e:Dynamic) {
			Sys.println("error: " + e);
		}
	}
}
