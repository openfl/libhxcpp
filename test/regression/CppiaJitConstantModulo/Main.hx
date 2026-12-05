// Under the JIT, an Int % a constant divisor other than 0 and -1, as in i % 1000,
// divides with the dividend straight in the register the division takes and the
// divisor as an immediate, with no check for 0 and -1, which take the Float path.
// The remainder has the sign of the dividend, as in compiled code: negative
// dividends and divisors, 1, Int's limits and a divisor of Int's minimum.
// The same cases run compiled into the host, then as a script with the JIT off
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

// The same cases as Script.hx, compiled into the host
class Compiled {
	public static function run() {
		var xs = [0, 1, -1, 7, -7, 999, -999, 1000, -1000, 123456789, -123456789, 2147483647, -2147483647 - 1];
		for (x in xs)
			Sys.println(x + ": " + [x % 1, x % 2, x % 3, x % 7, x % 1000, x % -3, x % -1000, x % 2147483647, x % (-2147483647 - 1), (x + 5) % 16].join(" "));
	}
}
