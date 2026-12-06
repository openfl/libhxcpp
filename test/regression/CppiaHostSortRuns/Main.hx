// Array.sort, which is host code, calls a script comparator as a run of typed
// calls: what each comparison would check is checked once, and each comparison
// then puts the two values and the captured variables in the comparator's frame
// and runs its compiled code. Comparators made in a loop with captures of their
// own, one counting its calls, a sort inside a comparator and inside a closure,
// Floats, a throw part way and the same comparator after it, collections inside
// the comparator, and long jitted sorts.
// The same sorts run compiled into the host, then as a script with the JIT off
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

// The same sorts as Script.hx, compiled into the host
class Compiled {
	public static function run() {
		var bias = 3;
		var base = [for (i in 0...40) (i * 37) % 23 - 5];

		// Comparators made in a loop, each with its own captures, used one after another
		var comparators = [for (k in 0...4) (a:Int, b:Int) -> k % 2 == 0 ? (a * k + bias) - (b * k + bias) : b - a];
		var orders = [];
		for (c in comparators) {
			var a = base.copy();
			a.sort(c);
			orders.push(a.slice(0, 8).join(","));
		}
		Sys.println('made in a loop $orders');

		// A comparator that counts its calls in what it captures
		var calls = 0;
		var counted = base.copy();
		counted.sort((a, b) -> {
			calls++;
			a - b;
		});
		Sys.println('counted $calls ${counted.slice(0, 10)}');

		// A sort inside a comparator, run while the outer one's calls are going on
		var inner = 0;
		var outer = [5, 3, 9, 1, 7];
		outer.sort((a, b) -> {
			var w = [a, b, a + b, 2];
			w.sort((p, q) -> q - p);
			inner += w[0];
			a - b;
		});
		Sys.println('sorted inside $outer $inner');

		// A sort inside a closure the script calls, and one of Floats
		var lists = [[3, 1, 2], [9, 7, 8, 6]].map(l -> {
			l.sort((p, q) -> p - q);
			l.join("/");
		});
		var floats = [2.5, -1.25, 0.5, 3.75, -0.5];
		floats.sort((a, b) -> a < b ? -1 : a > b ? 1 : 0);
		Sys.println('inside a closure $lists $floats');

		// A throw part way, then the same comparator again
		var thrower = (a:Int, b:Int) -> {
			if (a == 7 || b == 7)
				throw 'at 7';
			return a - b;
		};
		try {
			var t = [5, 9, 7, 1];
			t.sort(thrower);
		} catch (e:String) {
			Sys.println('throws $e');
		}
		var again = [4, 2, 8, 6];
		again.sort(thrower);
		Sys.println('after a throw $again');

		// Collections inside the comparator
		var collected = [for (i in 0...30) (i * 13) % 30];
		collected.sort((a, b) -> {
			if ((a + b) % 7 == 0)
				cpp.vm.Gc.run(false);
			a - b;
		});
		Sys.println('collecting ${collected.slice(0, 10)}');

		// Many comparisons, enough that each runs jitted
		var t = 0;
		for (r in 0...3) {
			var s = [for (i in 0...3000) i];
			s.sort((a, b) -> ((a * 7919 + r) % 3000) - ((b * 7919 + r) % 3000));
			t += s[r] + s[2999];
		}
		Sys.println('many $t');
	}
}
