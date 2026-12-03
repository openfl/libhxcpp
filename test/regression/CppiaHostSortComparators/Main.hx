// Array.sort calls a comparator that is a script closure taking two values of
// the element type with the values as they are, through the typed calls of
// hx/TypedCall.h, instead of with boxes of them. It sorts the same way either
// way, so the comparator is asked about the same pairs in the same order, even
// one that answers at random, throws, or changes the array.
// The same cases run with compiled comparators, which keep the boxes, then as a
// script with the JIT off and on, and print the same lines each time.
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
	static var seed = 1;
	static var calls = 0;

	static function next():Int {
		seed = (seed * 1103515245 + 12345) & 0x7fffffff;
		return seed;
	}

	static function ints(n:Int, range:Int):Array<Int> {
		return [for (i in 0...n) next() % range - (range >> 1)];
	}

	// A checksum of the order, so a long array prints as one number
	static function digest(a:Array<Int>):Int {
		var h = 17;
		for (v in a)
			h = (h * 31 + v) & 0xffffff;
		return h;
	}

	static function intCompare(a:Int, b:Int):Int {
		calls++;
		return a - b;
	}

	public static function run() {
		seed = 1;
		var a = ints(20, 1000);
		calls = 0;
		a.sort(intCompare);
		Sys.println('ints $a in $calls calls');

		// The pairs asked about, in order
		var b = [5, 3, 9, 1, 7, 3];
		var asked = [];
		b.sort(function(x:Int, y:Int):Int {
			asked.push('$x:$y');
			return x - y;
		});
		Sys.println('pairs $b asked ${asked.join(" ")}');

		// Equal keys keep their order
		var c = [0x305, 0x101, 0x302, 0x104, 0x201, 0x303, 0x102];
		c.sort((x:Int, y:Int) -> (x >> 8) - (y >> 8));
		Sys.println('stable ${[for (v in c) StringTools.hex(v)]}');

		// Longer than one run of the merge
		var d = ints(40000, 1 << 30);
		calls = 0;
		d.sort(intCompare);
		var ordered = true;
		for (i in 1...d.length)
			if (d[i - 1] > d[i])
				ordered = false;
		Sys.println('long ordered $ordered digest ${digest(d)} in $calls calls');

		// Answers at random: the order is whatever they make it, and the same every time
		var e = ints(40000, 1000);
		var answers = 7;
		e.sort(function(x:Int, y:Int):Int {
			answers = (answers * 1103515245 + 12345) & 0x7fffffff;
			return (answers >> 16) % 3 - 1;
		});
		Sys.println('random digest ${digest(e)} length ${e.length}');

		// Collections while it sorts
		var f = ints(30000, 100000);
		var count = 0;
		f.sort(function(x:Int, y:Int):Int {
			if (++count % 20000 == 0)
				cpp.vm.Gc.run(true);
			return y - x;
		});
		Sys.println('collected digest ${digest(f)} first ${f[0]} last ${f[f.length - 1]}');

		var g = [2.5, -0.0, 0.0, -1.5, 1e300, -1e-300, 3.0];
		g.sort((x:Float, y:Float) -> x < y ? -1 : x > y ? 1 : 0);
		Sys.println('floats $g 1/g[2] ${1 / g[2]} 1/g[3] ${1 / g[3]}');

		var h = [true, false, true, true, false];
		h.sort((x:Bool, y:Bool) -> (x ? 1 : 0) - (y ? 1 : 0));
		Sys.println('bools $h');

		var u:Array<cpp.UInt8> = [200, 3, 255, 0, 17];
		u.sort((x:cpp.UInt8, y:cpp.UInt8) -> x - y);
		Sys.println('uint8 $u');

		var s:Array<cpp.Float32> = [1.5, -2.25, 0.125, 8];
		s.sort((x:cpp.Float32, y:cpp.Float32) -> x < y ? 1 : x > y ? -1 : 0);
		Sys.println('float32 $s');

		// Comparators that do not take the values as they are, which keep the boxes
		var i = [4, 1, 3, 2];
		i.sort((x:Dynamic, y:Dynamic) -> Std.int(x - y));
		var j = [4, 1, 3, 2];
		var byFloat:Dynamic = (x:Float, y:Float) -> Std.int(y - x);
		j.sort(byFloat);
		Sys.println('dynamic $i float $j');

		// Results that are not an Int come back through their box
		var k = [3, 1, 2, 5, 4];
		var half:Dynamic = (x:Int, y:Int) -> (x - y) * 0.75;
		k.sort(half);
		var l = [3, 1, 2];
		var yes:Dynamic = (x:Int, y:Int) -> x > y;
		l.sort(yes);
		Sys.println('float results $k bool results $l');

		// Bound methods and static functions
		var m = [9, 2, 7];
		m.sort(new CompiledOrder(-1).compare);
		var n = [9, 2, 7];
		n.sort(intCompare);
		Sys.println('bound $m static $n');

		// A comparator that throws leaves the array as it was
		var o = [5, 4, 3, 2, 1];
		var left = 3;
		try {
			o.sort(function(x:Int, y:Int):Int {
				if (--left == 0)
					throw "stop";
				return x - y;
			});
		} catch (e:Dynamic) {
			Sys.println('throws $e $o');
		}

		// One that changes the length leaves the array as it left it
		var p = [3, 2, 1];
		var once = true;
		p.sort(function(x:Int, y:Int):Int {
			if (once) {
				once = false;
				p.push(99);
			}
			return x - y;
		});
		Sys.println('grown $p');

		// A host function as the comparator
		var q = [3, 1, 2];
		q.sort(Reflect.compare);
		Sys.println('host $q');
	}
}

class CompiledOrder {
	var sign:Int;

	public function new(sign:Int)
		this.sign = sign;

	public function compare(x:Int, y:Int):Int
		return sign * (x - y);
}
