// An Int or a Float a Dynamic holds is boxed: Ints from -1 to 1023, and whole
// Floats from -1 to 255, in boxes made once and shared, the rest in new ones,
// which the runtime allocates in line. A whole Float outside that range keeps a
// Float box, so Type.typeof and Std.isOfType see the same types as before. The
// results of a script's callbacks as the host holds them, and values the script
// boxes itself, on each side of each edge, kept through a collection.
// The same values run compiled into the host, then as a script with the JIT off
// and on, and print the same lines each time.
function main() {
	Sys.println("-- compiled");
	Compiled.run();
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

// The same values as Script.hx, compiled into the host
class Compiled {
	public static function run() {
		var ints = [-2, -1, 0, 1, 255, 256, 1000, 1023, 1024, 1025, 70000, -70000, 0x7fffffff];
		var floats = [-1.0, 0.0, -0.0, 0.5, 255.0, 256.0, 300.0, 1023.0, 1024.0, -2.0, 1e300];

		Sys.println('host ints ${HostBoxes.ints(ints, x -> x)}');
		Sys.println('host floats ${HostBoxes.floats(floats, x -> x)}');

		var out = [];
		for (i in ints) {
			var d:Dynamic = i;
			out.push(HostBoxes.describe(d));
		}
		Sys.println('script ints ${out.join(", ")}');
		out = [];
		for (f in floats) {
			var d:Dynamic = f;
			out.push(HostBoxes.describe(d));
		}
		Sys.println('script floats ${out.join(", ")}');

		// Shared boxes and new ones, kept through a collection
		var kept:Array<Dynamic> = [for (i in 0...6000) i - 1000];
		var floatsKept:Array<Dynamic> = [for (i in 0...3000) i * 0.5];
		cpp.vm.Gc.run(true);
		var t = 0.0;
		for (d in kept)
			t += d;
		for (d in floatsKept)
			t += d;
		Sys.println('kept $t ${kept[0]} ${kept[1500]} ${kept[5999]} ${floatsKept[2999]}');

		var bias = 0;
		Sys.println('sum ${HostBoxes.sum(5000, x -> (x * 7 + bias++) % 3000 - 500)}');
	}
}
