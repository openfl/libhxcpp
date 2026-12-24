// A local function is equal to itself alone, and a method taken as a value to the
// same method of the same object. A script's local functions were equal whenever
// they came from one place in the source and had the same this, whatever values
// they had captured, so a listener removed by its function could be another one.
// The same cases run as compiled code, then as a script with the JIT off and on,
// and print the same lines.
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
