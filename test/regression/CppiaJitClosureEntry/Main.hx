// Under the JIT, a script calling one of its closures whose function takes the
// arguments and gives the result as they are checks that in line, and writes
// this and the captured variables into the frame in line, a word or 4 bytes at a
// time from a list the function keeps, before calling its code, where it called a
// helper that did all of it. Anything else still goes the general way: null,
// another kind of function, other types, a function not compiled yet, a frame
// that does not fit the stack.
// The same cases run as compiled code, then as a script with the JIT off and on,
// and print the same lines each time. Each script run has a new script stack,
// of 1 MB and then 2 MB, of which 128 KB is committed at first, so that the
// deepest recursion commits more.
function main() {
	Sys.println("-- compiled");
	Compiled.run();
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [false, true]) {
		Sys.println(jit ? "-- script, JIT on" : "-- script, JIT off");
		untyped __global__.__scriptable_cppia_set_stack_size((jit ? 2 : 1) * 1024 * 1024);
		cpp.cppia.Host.enableJit(jit);
		try {
			cpp.cppia.Host.runFile(script);
		} catch (e:Dynamic) {
			Sys.println("error: " + e);
		}
	}
}

// The same cases as Script.hx, compiled into the host
class CompiledHolder {
	public var base:Int;
	public var name:String;
	public var callback:Int->Int;

	public function new(base:Int, name:String) {
		this.base = base;
		this.name = name;
		var shift = 3;
		callback = x -> x + shift + this.base;
	}

	public function add(x:Int):Int {
		base += x;
		return base;
	}

	// this, an Int and a String, in a closure of a method
	public function maker(step:Int, tag:String):Int->Int {
		return x -> x * step + base + tag.length + name.length;
	}
}

class Compiled {
	static function twice(x:Int):Int
		return x * 2;

	// One capture of each kind and size, none, an Int, a Bool, a Float, a String
	// and objects, all called through one call site
	static function sizes():Array<Int->String> {
		var i = 7;
		var b = true;
		var f = 2.5;
		var s = "str";
		var a = [4, 5, 6];
		var d:Dynamic = "dyn";
		var h = new CompiledHolder(1, "h");
		return [
			x -> "none " + x,
			x -> "int " + (x + i),
			x -> "bool " + (b && x % 2 == 0),
			x -> "float " + (x * f),
			x -> "string " + s + x,
			x -> "array " + a[x % 3],
			x -> "dynamic " + d + x,
			x -> "object " + (h.base + x),
		];
	}

	// Ints between wider captures, so the closure has whole words and 4 bytes to
	// move, with an argument of each kind that the captures go after
	static function mixed(n:Int):(Int, Float, String, Dynamic) -> String {
		var i1 = n, s1 = "m" + n, i2 = n + 1, f1 = n * 0.5, i3 = n + 2, o1 = [n], i4 = n + 3;
		return (a:Int, b:Float, c:String, d:Dynamic) -> {
			var local = a * 10;
			return '$local $b $c $d $i1 $s1 $i2 $f1 $i3 ${o1[0]} $i4';
		};
	}

	// Only Ints, which on 64 bits are no whole words
	static function intsOnly(n:Int):Int->Int {
		var a = n, b = n * 2, c = n * 3;
		return x -> x + a + b * 10 + c * 100;
	}

	// Only whole words
	static function wordsOnly(n:Int):Int->String {
		var s = "w" + n, f = n * 1.5, o = [n, n];
		return x -> s + (f + x) + o.length;
	}

	// A closure with a small frame calling one with a large one, twelve Strings
	// captured and twenty-four of its own, which calls it back. The large frames
	// pass where the script stack was first committed to well before the
	// deepest, so a call from a small frame finds no room for the large one and
	// goes the general way, which commits more
	static function deep():Int->Int {
		var c0 = "a", c1 = "bb", c2 = "c", c3 = "dd", c4 = "e", c5 = "ff";
		var c6 = "g", c7 = "hh", c8 = "i", c9 = "jj", c10 = "k", c11 = "ll";
		var large:Int->Int = null;
		var small = n -> {
			var r:Int = large(n);
			return r;
		};
		large = n -> {
			if (n == 0)
				return 0;
			var l0 = c0 + n, l1 = c1 + n, l2 = c2 + n, l3 = c3 + n, l4 = c4 + n, l5 = c5 + n;
			var l6 = c6 + n, l7 = c7 + n, l8 = c8 + n, l9 = c9 + n, l10 = c10 + n, l11 = c11 + n;
			var m0 = l0 + c0, m1 = l1 + c1, m2 = l2 + c2, m3 = l3 + c3, m4 = l4 + c4, m5 = l5 + c5;
			var m6 = l6 + c6, m7 = l7 + c7, m8 = l8 + c8, m9 = l9 + c9, m10 = l10 + c10, m11 = l11 + c11;
			var below:Int = small(n - 1);
			var digits = Std.string(n).length;
			var lengths = l0.length + l1.length + l2.length + l3.length + l4.length + l5.length + l6.length + l7.length + l8.length
				+ l9.length + l10.length + l11.length + m0.length + m1.length + m2.length + m3.length + m4.length + m5.length
				+ m6.length + m7.length + m8.length + m9.length + m10.length + m11.length;
			return 1 + below + lengths - 24 * digits - 54;
		};
		return small;
	}

	public static function run() {
		// Each closure's first call compiles it, the general way, and the next
		// ones call its code
		var bySize = sizes();
		var lines = [];
		for (round in 0...3)
			lines.push([for (f in bySize) f(round)].join(","));
		Sys.println('sizes ${lines.join(" | ")}');

		var m = mixed(4);
		var m1:String = m(1, 0.5, "x", [1, 2]);
		var m2:String = m(2, 1.5, "y", null);
		var m3:String = mixed(9)(3, 2.25, "z", "d");
		Sys.println('mixed $m1 | $m2 | $m3');
		var ints = intsOnly(3);
		var words = wordsOnly(2);
		var i1:Int = ints(1);
		var i2:Int = ints(2);
		var w1:String = words(1);
		var w2:String = words(2);
		Sys.println('parts $i1 $i2 $w1 $w2');

		var k = 5;
		var t = "tt";
		var noArgs = () -> k * 10 + t.length;
		var noCaptures = () -> 42;
		var n1:Int = noArgs();
		var n2:Int = noCaptures();
		Sys.println('no arguments $n1 $n2');

		// One call site, closures of each layout in turn, with this, bound
		// methods and a static function
		var holder = new CompiledHolder(10, "holder");
		var site:Array<Int->Int> = [
			twice,
			x -> x + 1,
			intsOnly(2),
			holder.add,
			holder.maker(3, "ab"),
			holder.callback,
			x -> x * k + t.length,
			x -> {
				var a:Int = ints(x);
				var b:String = words(x);
				return a - b.length;
			},
		];
		var sum = 0;
		for (round in 0...200)
			for (f in site) {
				var result:Int = f(round);
				sum += result % 1000;
			}
		Sys.println('one site $sum ${holder.base}');

		// Results that feed an operator, which are boxed, and the same values
		// as they are
		var boxed = 0;
		for (round in 0...4)
			for (f in site)
				boxed += f(round) % 1000 + twice(round);
		Sys.println('boxed $boxed ${holder.base}');

		// A closure kept in a field, called through it
		var other = new CompiledHolder(20, "other");
		var c1:Int = other.callback(1);
		var c2:Int = holder.callback(2);
		Sys.println('field $c1 $c2');

		// Calls whose types are not the function's go the general way
		var takesFloat:Dynamic = (x:Float) -> x / 4;
		var asIntArgument:Int->Dynamic = takesFloat;
		var returnsInt:Dynamic = (x:Int) -> x * 3;
		var asFloatResult:Int->Float = returnsInt;
		var withDefault:Dynamic = (x:Int, ?y:Int = 3) -> x * y;
		var asOneArgument:Int->Int = withDefault;
		var host:Int->Dynamic = Std.string;
		var takesArray = (a:Array<Int>) -> a.length;
		var r1:Dynamic = asIntArgument(2);
		var r2:Float = asFloatResult(2);
		var r3:Int = asOneArgument(4);
		var r4:Dynamic = host(6);
		var r5:Int = takesArray([1, 2, 3]);
		Sys.println('mismatch $r1 $r2 $r3 $r4 $r5');

		// A result not used: the arguments alone must match
		var noted = [];
		var note = (x:Int) -> {
			noted.push(x);
			return x * 2;
		};
		for (x in 0...4)
			note(x);
		Sys.println('result unused $noted');

		var none:Int->Int = null;
		var tries = [];
		for (round in 0...2)
			tries.push(try {
				var r:Int = none(round);
				Std.string(r);
			} catch (e:Dynamic) "throws");
		Sys.println('null $tries');

		// A throw from a closure with captures, caught where it was called, and
		// through two closures, the outer catching
		var sCap = "cap";
		var fCap = 1.5;
		var iCap = 4;
		var thrower = (x:Int) -> {
			if (x % 2 == 1)
				throw sCap + x;
			return Std.int(x * fCap) + iCap;
		};
		var outcome = [];
		for (x in 0...5)
			try {
				var r:Int = thrower(x);
				outcome.push(Std.string(r));
			} catch (e:String) {
				outcome.push(e);
			}
		var middle = (x:Int) -> {
			var r:Int = thrower(x);
			return r * 2;
		};
		var outer = (x:Int) -> {
			try {
				var r:Int = middle(x);
				return r;
			} catch (e:String) {
				return -e.length;
			}
		};
		var o1:Int = outer(2);
		var o2:Int = outer(3);
		var o3:Int = thrower(4);
		Sys.println('throws $outcome $o1 $o2 $o3');

		// Recursion through a captured variable, whose first call compiles it
		var fib:Int->Int = null;
		fib = n -> {
			if (n < 2)
				return n;
			var a:Int = fib(n - 1);
			var b:Int = fib(n - 2);
			return a + b;
		};
		var f20:Int = fib(20);
		Sys.println('recursion $f20');
		var down = deep();
		var d1:Int = down(250);
		var d2:Int = down(10);
		Sys.println('deep $d1 $d2');

		// Strings and objects captured, called after a collection
		var made = [for (n in 0...50) wordsOnly(n)];
		cpp.vm.Gc.run(true);
		var length = 0;
		for (n in 0...made.length) {
			var text:String = made[n](n);
			length += text.length;
		}
		Sys.println('after a collection $length');
	}
}
