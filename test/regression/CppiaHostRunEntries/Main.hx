// Host code calls a script closure through a compiled entry made for the
// function and the kinds of its arguments and result: it puts the arguments,
// this and the captured variables in the frame, runs the compiled code and gives
// the result, boxing it where the call wants an object, as the typed call did in
// C++. Array.sort's runs of calls and each typed call from host code use it.
// Captured variables of each size and this, comparators of Ints, Floats and Bools,
// a method as the comparator, results boxed for Haxe 4 host code, one function
// called with more kinds of call than it keeps entries for, throws part way,
// calls back and forth through the host deeper than the script stack first has
// room for, where the entry leaves the call to the typed call, which grows the
// stack, and collections between calls.
// The same cases run compiled into the host, then as a script with the JIT on
// and off, and print the same lines each time. The JIT runs first, on a script
// stack with only what it first commits.
function main() {
	// A stack that grows past what it first commits
	untyped __global__.__scriptable_cppia_set_stack_size(1024 * 1024);
	Sys.println("-- compiled");
	new Compiled().run();
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [true, false]) {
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
	var scale = 3;
	var tag = "t";

	public function new() {}

	function byScale(a:Int, b:Int):Int
		return (a * scale) % 7 - (b * scale) % 7;

	// 16 Floats, which every function it is inlined into keeps in its frame
	static inline function locals(n:Float):Float {
		var a = n, b = a + 1, c = b + 1, d = c + 1, e = d + 1, f = e + 1, g = f + 1, h = g + 1;
		var i = h + 1, j = i + 1, k = j + 1, l = k + 1, m = l + 1, o = m + 1, p = o + 1, q = p + 1;
		return a + q;
	}

	public function run() {
		// Captured variables of each size, and this
		var i = 5;
		var x = 0.25;
		var s = "ab";
		var flag = true;
		var arr = [1, 2, 3];
		var fi = (n:Int) -> n * i + arr[n % 3] + scale + (flag ? 1 : 0);
		var ff = (v:Float) -> v * x + i + s.length;
		var fb = (b:Bool) -> b != flag;
		var fs = (t:String) -> t + s + tag + i;
		HostRuns.typed("captures", fi, ff, fb, fs);

		// Comparators with captured variables of each size, of Ints, Floats and Bools
		var ints = [for (k in 0...30) (k * 17) % 31];
		ints.sort((a, b) -> (a * i + Std.int(x * 4) + s.length + arr[1]) % 11 - (b * i + Std.int(x * 4) + s.length + arr[1]) % 11);
		var floats = [for (k in 0...12) ((k * 7) % 12) * 0.75 - 3];
		floats.sort((a, b) -> a * x < b * x ? -1 : a * x > b * x ? 1 : 0);
		var bools = [for (k in 0...9) k % 3 == 0];
		bools.sort((a, b) -> (a == flag ? 1 : 0) - (b == flag ? 1 : 0));
		Sys.println('sorted ${ints.slice(0, 12)} $floats $bools');

		// A method of this as the comparator
		var byMethod = ints.copy();
		byMethod.sort(byScale);
		Sys.println('by a method ${byMethod.slice(0, 12)}');

		// Results the call boxes, as Haxe 4 host code wants them
		HostRuns.each("boxed ints", (n:Int) -> n * 300 + i, [0, 1, 3, 4, -1]);
		HostRuns.each("boxed floats", (n:Int) -> n * 0.5 + x, [0, 1, 2, 3]);
		HostRuns.each("boxed strings", (n:Int) -> s + n, [0, 7]);
		HostRuns.each("boxed bools", (n:Int) -> n % 2 == 0, [0, 1, 2]);
		HostRuns.each("objects", (n:Int) -> [n, i], [0, 4]);

		// One function called with every kind of argument and result
		var calls = 0;
		HostRuns.kinds((n:Int) -> {
			calls++;
			n * 7 + i;
		});
		Sys.println('kinds called $calls times');

		// A throw part way through calls, and calls after it
		var thrown = 0;
		var last = "";
		for (k in 0...3) {
			try {
				HostRuns.typed("never", (n:Int) -> {
					if (n == 3 + k)
						throw 'at $n $s';
					return n;
				}, ff, fb, fs);
			} catch (e:String) {
				thrown++;
				last = e;
			}
		}
		Sys.println('throws $thrown $last $i $x $s $flag $arr');
		HostRuns.typed("after throws", fi, ff, fb, fs);

		// Calls back and forth through the host, deeper than the script stack
		//  first has room for, 128 Floats a level
		var deep:Int->Float = null;
		deep = function(n:Int):Float {
			if (n == 0)
				return x;
			return locals(n) + locals(n) + locals(n) + locals(n) + locals(n) + locals(n) + locals(n) + locals(n) + HostRuns.call(deep, n - 1);
		};
		Sys.println('deep ${deep(140)} ${deep(3)}');

		// Collections between calls of a closure holding objects
		var held = [for (k in 0...10) [k, k * 2]];
		Sys.println('collecting ${HostRuns.collecting(n -> held[n % 10][1] + [n, i].length)}');
	}
}
