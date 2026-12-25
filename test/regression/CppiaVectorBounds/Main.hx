// haxe.ds.Vector reads and writes its elements with unsafeGet and unsafeSet, as
// Bytes.fastGet reads a byte, and Haxe leaves the position to the caller. The
// cppia JIT did not check it, so a script could read and write past an array's
// storage, and the interpreter grew the array for a write past its end. In a
// script an element outside reads as the type's zero now, and a write outside
// changes nothing, interpreted and under the JIT. The script reads and writes
// each type of element at the first and the last position, one past each end
// and further out.
class Main {
	static function main() {
		Arrays.make();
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
