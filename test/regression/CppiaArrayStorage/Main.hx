import cpp.cppia.Host;

// Every read and write of an array's element in a cppia script is checked
// against the array's length. A script could set that length itself, with
// untyped, and a String's too: the storage stayed as it was, and the script then
// read and wrote past it, interpreted and under the JIT. A script that writes a
// length fails to load now. Each script here holds one such write, to an array
// laid in the middle of a larger one, and then tries the elements after it.
class Main {
	static function run(name:String) {
		var path = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), name + ".cppia"]);
		try {
			Host.runFile(path);
		} catch (e:Dynamic) {
			Sys.println("  " + e);
		}
		if (!Arrays.intact())
			Sys.println("  wrote past the array");
	}

	static function main() {
		for (jit in [false, true]) {
			Host.enableJit(jit);
			for (kind in ["ints", "floats", "bools", "strings", "items", "dynamics", "text"])
				for (write in ["set", "add", "increment"]) {
					Arrays.reset();
					Sys.println('${jit ? "jit" : "interpreted"}, $kind, $write');
					run('$kind-$write');
				}
			Arrays.reset();
			Sys.println('${jit ? "jit" : "interpreted"}, reads');
			run("reads");
			Sys.println('${jit ? "jit" : "interpreted"}, views');
			run("views");
		}
	}
}
