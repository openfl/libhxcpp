// A script could read and write past the array behind a haxe.io.Bytes: the
// functions that read and write values in a buffer used any position they were
// given, and Bytes.length, which Bytes compares a position with, can be set
// through a Dynamic. They check the array's own length now. The script calls
// each of them, and what Bytes makes of them, at the first and the last
// position that fits, one past each end and further out, interpreted and under
// the JIT, and each error is one it can catch.
class Main {
	static function main() {
		Guarded.make();
		var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
		for (jit in [false, true]) {
			Sys.println(jit ? "jit" : "interpreted");
			cpp.cppia.Host.enableJit(jit);
			try {
				cpp.cppia.Host.runFile(script);
			} catch (e:Dynamic) {
				Sys.println("error: " + e);
			}
		}
	}
}
