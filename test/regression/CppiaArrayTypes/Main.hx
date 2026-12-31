import cpp.cppia.Host;

// A cppia script says of an array what its elements are, and untyped or a cast
// lets it say what the array does not hold. The runtime took its word: an array
// of 4 bytes used as an Array<Float> was read and written 8 bytes a position,
// past its storage, interpreted and under the JIT, while every position was
// below the length. A script converts such an array where it takes it now, as
// compiled code does, whose answers for the pairs these are, and what is no
// array at all is an invalid cast. The arrays here are laid in the middle of
// larger ones, so a stray read or write shows.
class Main {
	static function run(name:String) {
		var path = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), name + ".cppia"]);
		try {
			Host.runFile(path);
		} catch (e:Dynamic) {
			Sys.println("  " + e);
		}
	}

	static function main() {
		Arrays.reset();
		for (jit in [false, true]) {
			Host.enableJit(jit);
			for (name in ["pairs", "calls"]) {
				Sys.println('${jit ? "jit" : "interpreted"}, $name');
				run(name);
			}
		}
	}
}
