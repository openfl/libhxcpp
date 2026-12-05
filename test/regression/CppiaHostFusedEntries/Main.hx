// Host code calling a script closure with a typed call, through
// ::hx::callScript_ helpers, Dynamic or Array.sort, runs the function's body
// compiled as the call's entry under the JIT: the entry takes the arguments,
// copies this and the captured variables, makes the frame, writes the result
// and puts the context back itself. Each argument and result kind, objects and
// boxed results, locals in registers, a throw caught by host code and by the
// script and the calls after it, a throw from nested calls and from a sort's
// comparator, a collection during the call, and recursion back into the host
// deep enough that the script stack grows.
// The same cases run compiled into the host, then as a script with the JIT on
// and off, and print the same lines each time. The JIT runs first, on a script
// stack with only what it first commits.
function main() {
	// A stack that grows past what it first commits
	untyped __global__.__scriptable_cppia_set_stack_size(1024 * 1024);
	Sys.println("-- compiled");
	Compiled.run();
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
class CompiledCounter {
	public var total = 0;

	public function new() {}

	public function add(x:Int):Int {
		total += x;
		return total;
	}
}

class Compiled {
	static var deep:Int->Int;

	public static function run() {
		// Each argument and result kind, with captured variables of each kind
		var k = 3;
		var scale = 0.5;
		var tag = "t";
		var list = [1, 2];
		Sys.println("kinds " + [
			Std.string(HostCalls.i(() -> k * 5 + list.length)),
			Std.string(HostCalls.f(() -> k * scale)),
			Std.string(HostCalls.b(() -> tag == "t")),
			Std.string(HostCalls.ii(x -> x * k + list[1], 4)),
			Std.string(HostCalls.ff(x -> x * scale + 0.25, 2.5)),
			Std.string(HostCalls.bb(b -> !b && k > 2, false)),
			Std.string(HostCalls.ib(x -> x > k, 2)),
			Std.string(HostCalls.ifbif((a, x, b, c) -> b ? a * x + c : x, 4, 0.5, true, 1)),
		].join(" "));
		var log = [];
		HostCalls.v(() -> log.push("v" + k));
		HostCalls.iv(x -> log.push(tag + x), 7);
		Sys.println("no result " + log.join(","));
		var counter = new CompiledCounter();
		HostCalls.ii(counter.add, 5);
		Sys.println("bound method " + HostCalls.ii(counter.add, 6) + " " + HostCalls.repeat(counter.add, 10));

		// Objects as arguments and results, as host code calling through Dynamic has
		//  them, and an Int and a Float result boxed for it
		Sys.println("objects " + HostCalls.str(s -> s + tag + k, "a") + " " + HostCalls.arr(a -> a.concat([k]), [9]).join(",") + " "
			+ HostCalls.boxedInt(x -> x * k, 7) + " " + HostCalls.boxedFloat(x -> x * scale, 3));

		// A function with locals in registers, called once and many times
		var heavy = (n:Int) -> {
			var a = 0, b = 1, c = 2, d = 3, e = 4.5, g = 0.25;
			for (i in 0...n) {
				a += i;
				b = (b * 3 + a) & 1023;
				c ^= b;
				d += c & 7;
				e = e * 0.5 + i;
				g += e;
			}
			return a + b + c + d + Std.int(e) + Std.int(g);
		};
		Sys.println("registers " + HostCalls.ii(heavy, 100) + " " + HostCalls.repeat(heavy, 20));

		// A throw from the function, caught by host code and by the script, then calls
		//  after it, a throw from inside nested calls, and one from a sort's comparator
		var thrower = (x:Int) -> {
			if (x > 2)
				throw "big " + x;
			return x * 10;
		};
		Sys.println("throws " + HostCalls.catchII(thrower, 1) + " " + HostCalls.catchII(thrower, 5) + " " + HostCalls.catchII(thrower, 2));
		var caught = try Std.string(HostCalls.ii(thrower, 9)) catch (e:String) "script caught " + e;
		var after = HostCalls.ii(x -> x + k, 1);
		Sys.println(caught + ", then " + after + " " + k + " " + scale + " " + tag + " " + list);
		var inner = (x:Int) -> HostCalls.ii(thrower, x + 3) + 1;
		Sys.println("nested throw " + HostCalls.catchII(inner, 1) + " " + HostCalls.catchII(inner, -2));
		var values = [5, 3, 8, 1, 9, 2];
		var compares = 0;
		var sortThrow = try {
			values.sort((a, b) -> {
				if (++compares == 3)
					throw "third compare";
				return a - b;
			});
			"sorted";
		} catch (e:String) e;
		values.sort((a, b) -> a - b);
		Sys.println("sort " + sortThrow + " " + values);

		// A collection during the call, which finds the objects in its frame
		var made = HostCalls.str(s -> {
			var keep = [for (i in 0...50) s + i];
			var other = {name: s, count: keep.length};
			HostCalls.gc();
			var junk = 0;
			for (i in 0...5000)
				junk += [i, i + 1].length;
			HostCalls.gc();
			return keep[49] + other.name + other.count + junk;
		}, "g");
		var boxedAfter = HostCalls.boxedFloat(x -> {
			var a = [x * 0.5];
			HostCalls.gc();
			return a[0] + 0.25;
		}, 3);
		var sum = HostCalls.repeat(x -> {
			var a = [x, x + 1];
			if (x % 50 == 0)
				HostCalls.gc();
			return a[1];
		}, 200);
		Sys.println("collection " + made + " " + boxedAfter + " " + sum);

		// Recursion back into the host and into the script, deep enough with these
		//  frames that the script stack grows
		deep = n -> {
			var a0 = n * 0 * 0.5, a1 = n * 1 * 0.5, a2 = n * 2 * 0.5, a3 = n * 3 * 0.5, a4 = n * 4 * 0.5, a5 = n * 5 * 0.5, a6 = n * 6 * 0.5, a7 = n * 7 * 0.5, a8 = n * 8 * 0.5, a9 = n * 9 * 0.5, a10 = n * 10 * 0.5, a11 = n * 11 * 0.5, a12 = n * 12 * 0.5, a13 = n * 13 * 0.5, a14 = n * 14 * 0.5, a15 = n * 15 * 0.5, a16 = n * 16 * 0.5, a17 = n * 17 * 0.5, a18 = n * 18 * 0.5, a19 = n * 19 * 0.5, a20 = n * 20 * 0.5, a21 = n * 21 * 0.5, a22 = n * 22 * 0.5, a23 = n * 23 * 0.5, a24 = n * 24 * 0.5, a25 = n * 25 * 0.5, a26 = n * 26 * 0.5, a27 = n * 27 * 0.5, a28 = n * 28 * 0.5, a29 = n * 29 * 0.5, a30 = n * 30 * 0.5, a31 = n * 31 * 0.5, a32 = n * 32 * 0.5, a33 = n * 33 * 0.5, a34 = n * 34 * 0.5, a35 = n * 35 * 0.5, a36 = n * 36 * 0.5, a37 = n * 37 * 0.5, a38 = n * 38 * 0.5, a39 = n * 39 * 0.5;
			if (n == 0)
				return 0;
			return HostCalls.ii(deep, n - 1) + 1 + Std.int(a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9 + a10 + a11 + a12 + a13 + a14 + a15 + a16 + a17 + a18 + a19 + a20 + a21 + a22 + a23 + a24 + a25 + a26 + a27 + a28 + a29 + a30 + a31 + a32 + a33 + a34 + a35 + a36 + a37 + a38 + a39);
		};
		Sys.println("recursion " + HostCalls.ii(deep, 400) + " " + HostCalls.ii(deep, 3));
	}
}
