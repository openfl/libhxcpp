// Under the JIT, an operator or a conversion whose operand is a Dynamic holding an
// Int or a Float reads the value from the box in line, and leaves anything else,
// null, Strings, Bools, Int64s and other objects, to the runtime's Dynamic
// operators.
// Results are as they were: % on Ints in boxes is fmod's, -0 included, + on two
// Ints wraps, comparisons with NaN are false but for !=, and whole Floats from 256
// on keep their Float boxes.
// The same cases run as compiled code, then as a script with the JIT off and on,
// and print the same lines each time.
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
	// Each kind of value a Dynamic holds: Ints in and out of the shared boxes, whole
	// Floats that box as Ints and as Floats, other Floats, and values that are not
	// numbers
	static function values():Array<Dynamic> {
		var negZero = -1 / Math.POSITIVE_INFINITY;
		return [
			0, 1, -1, 7, -7, 255, 256, 1023, 1024, 3000, -3000, 2147483647, -2147483647 - 1,
			0.5, -2.5, 5.0, 256.0, 300.0, negZero, 1e10, -3e9, Math.NaN, Math.POSITIVE_INFINITY, Math.NEGATIVE_INFINITY,
			null, "12", "abc", true, false, haxe.Int64.make(0, 5), haxe.Int64.make(1, 0)
		];
	}

	static function num(x:Float):String
		return x == 0 && 1 / x < 0 ? "-0" : Std.string(x);

	// A value and the kind of box that holds it
	static function boxed(x:Dynamic):String {
		var kind = switch (Type.typeof(x)) {
			case TInt: "i";
			case TFloat: "f";
			case TBool: "b";
			case TNull: "n";
			default: "s";
		}
		return (Type.typeof(x) == TFloat ? num(x) : Std.string(x)) + kind;
	}

	static function flags(results:Array<Bool>):String
		return [for (r in results) r ? "t" : "f"].join("");

	// What has no defined Int is left out of the conversions to Int: a Float that
	// is past an Int or not a number, which x86 makes -2147483648 and arm64
	// saturates, and a String whose number is past an Int, which converts as the
	// C library's atoi reads it
	static function convertsToInt(x:Dynamic):Bool {
		if (Std.isOfType(x, Float) && !haxe.Int64.isInt64(x)) {
			var f:Float = x;
			return f >= -2147483648.0 && f < 2147483648.0;
		}
		if (!Std.isOfType(x, String))
			return true;
		var s:String = x;
		var negative = s.charAt(0) == "-";
		var k = negative ? 1 : 0;
		var value = 0.0;
		while (k < s.length && s.charCodeAt(k) >= "0".code && s.charCodeAt(k) <= "9".code && value <= 2147483648.0) {
			value = value * 10 + (s.charCodeAt(k) - "0".code);
			k++;
		}
		return value <= (negative ? 2147483648.0 : 2147483647.0);
	}

	public static function run() {
		var vals = values();

		// Conversions to Int and Float, and the operators that convert their operand
		// A script checks that a Dynamic it takes as a Float is a number, as a
		// Dynamic operand of -, * and / is, so those have only numbers and null
		var numbers:Array<Dynamic> = [for (v in vals) if (v == null || Std.isOfType(v, Float)) v];
		var toInt = [];
		var toFloat = [];
		for (v in vals) {
			if (convertsToInt(v)) {
				var i:Int = v;
				toInt.push('$i');
			} else
				toInt.push("-");
		}
		for (v in numbers) {
			var f:Float = v;
			toFloat.push(num(f));
		}
		Sys.println('to Int ${toInt.join(" ")}');
		Sys.println('to Float ${toFloat.join(" ")}');
		var bits = [];
		for (v in vals)
			bits.push(convertsToInt(v) ? [v & 0xff, v | 0, v ^ 5, v << 3, v >> 1, v >>> 28, ~v].join(",") : "-");
		Sys.println('bits ${bits.join(" ")}');
		var floatOps = [];
		for (v in numbers)
			floatOps.push([num(v / 4), num(v - 0.25), num(2.5 * v), num(v * 0.5), num(v / v)].join(","));
		Sys.println('with Floats ${floatOps.join(" ")}');

		// % on a Dynamic and an Int, an Int and a Dynamic, and two Dynamics, as Floats
		for (d in [1000, 7, -7, 2, 1, -1, 0]) {
			var r = [];
			for (v in vals)
				r.push(num(v % d));
			Sys.println('% $d ${r.join(" ")}');
		}
		for (n in [13, -13, 0, 2147483647]) {
			var r = [];
			for (v in vals)
				r.push(num(n % v));
			Sys.println('$n % ${r.join(" ")}');
		}
		var mods = [];
		var divisors:Array<Dynamic> = [7, -7, 1, -1, 0, 2.5, 300.0, null, "3"];
		for (v in vals)
			for (d in divisors)
				mods.push(num(v % d));
		Sys.println('% Dynamic ${mods.join(" ")}');
		// As Ints, and kept in a Dynamic
		var asInt = [];
		var asDynamic = [];
		for (v in vals) {
			var i:Int = Std.int(v % 7);
			var d:Dynamic = v % 7;
			asInt.push(i);
			asDynamic.push(boxed(d));
		}
		Sys.println('% 7 as Int ${asInt.join(" ")}');
		Sys.println('% 7 as Dynamic ${asDynamic.join(" ")}');

		// Comparisons with another Dynamic, an Int, an Int variable and a Float
		var others:Array<Dynamic> = [7, -7, 300.0, 0.5, Math.NaN, -1 / Math.POSITIVE_INFINITY, 0, "12", true, null];
		for (o in others) {
			var lt = [], le = [], gt = [], ge = [], eq = [], ne = [];
			for (v in vals) {
				lt.push(v < o);
				le.push(v <= o);
				gt.push(v > o);
				ge.push(v >= o);
				eq.push(v == o);
				ne.push(v != o);
			}
			Sys.println('Dynamic ${boxed(o)} ${flags(lt)} ${flags(le)} ${flags(gt)} ${flags(ge)} ${flags(eq)} ${flags(ne)}');
		}
		var seven = 7;
		var big = 3000;
		var half = 0.5;
		var nan = Math.NaN;
		var lt = [], le = [], gt = [], ge = [], eq = [], ne = [];
		for (v in vals) {
			lt.push(v < 7);
			le.push(v <= seven);
			gt.push(v > big);
			ge.push(half >= v);
			eq.push(v == 256);
			ne.push(seven != v);
		}
		Sys.println('typed ${flags(lt)} ${flags(le)} ${flags(gt)} ${flags(ge)} ${flags(eq)} ${flags(ne)}');
		lt = [];
		le = [];
		gt = [];
		ge = [];
		eq = [];
		ne = [];
		for (v in vals) {
			lt.push(v < half);
			le.push(nan <= v);
			gt.push(v > 0.0);
			ge.push(v >= -2.5);
			eq.push(v == 300.0);
			ne.push(v != nan);
		}
		Sys.println('typed Float ${flags(lt)} ${flags(le)} ${flags(gt)} ${flags(ge)} ${flags(eq)} ${flags(ne)}');
		var branches = 0;
		for (v in vals) {
			if (v < 7)
				branches += 1;
			if (v == 0)
				branches += 10;
			if (!(v >= 256))
				branches += 100;
			if (v != seven && v > -7)
				branches += 1000;
		}
		Sys.println('branches $branches');

		// Operators converting a Dynamic to a Float, on Ints that do not overflow
		var small = numbers.slice(0, 11).concat(numbers.slice(13));
		var intOps = [];
		for (v in small)
			intOps.push([num(v - 1), num(v * 3), v == null ? "" : num(-v), num(v * v), num(seven * v)].join(","));
		Sys.println('with Ints ${intOps.join(" ")}');

		// + on a Dynamic and an Int, which a script boxes, on numbers and Strings
		var plusInt = [];
		for (v in vals)
			if (v != null && !Std.isOfType(v, Bool)) {
				var s:Dynamic = v + 1;
				var r:Dynamic = v + seven;
				var i = "-";
				if (convertsToInt(v + big)) {
					var n:Int = v + big;
					i = '$n';
				}
				var f = Std.isOfType(v, Float) ? num(v + seven) : "";
				plusInt.push([boxed(s), boxed(r), i, f].join(","));
			}
		Sys.println('Dynamic + Int ${plusInt.join(" ")}');

		// + on two Dynamics, kept as a Dynamic, and as an Int and a Float
		var sums = [];
		var asInts = [];
		var asFloats = [];
		var addends:Array<Dynamic> = [1, -1, 2147483647, 0.5, 300.0, -1 / Math.POSITIVE_INFINITY, null, "x", false];
		for (v in vals)
			for (a in addends) {
				var s:Dynamic = v + a;
				sums.push(boxed(s));
				if (convertsToInt(s)) {
					var i:Int = v + a;
					asInts.push('$i');
				} else
					asInts.push("-");
				if (Std.isOfType(s, Float)) {
					var f:Float = v + a;
					asFloats.push(num(f));
				}
			}
		Sys.println('Dynamic + Dynamic ${sums.join(" ")}');
		Sys.println('as Int ${asInts.join(" ")}');
		Sys.println('as Float ${asFloats.join(" ")}');

		// Closure results, which a script has as Dynamic, in loops long enough to
		// collect the boxes the results need
		var scale = 3;
		var f = function(x:Int):Int return (x * scale) & 4095;
		var g = function(x:Int):Float return x * 0.75 - 100;
		var fits:Array<Dynamic> = [for (v in numbers) if (v != null && convertsToInt(v)) v];
		var h = function(x:Int):Dynamic return fits[x % fits.length];
		var sum = 0;
		var count = 0;
		var fsum = 0.0;
		var mixed = 0;
		for (i in 0...300000) {
			// As the bench workload closure_expr has it; compiled code takes the result
			// of % on a Dynamic as a Float, so the & is on its own
			sum = sum + f(i) % 1000;
			sum &= 0xffffff;
			if (f(i) > 2000)
				count++;
			if (f(i) % 7 == 3)
				count += 2;
			fsum += g(i) % 360;
			if (g(i) < f(i))
				mixed++;
			var k:Int = f(i) + f(i + 1);
			mixed = (mixed + k) & 0xfffff;
		}
		Sys.println('closures $sum $count ${num(fsum)} $mixed');
		var dsum = 0.0;
		var dints = 0;
		var dflags = 0;
		var dbits = 0;
		var dtyped = 0;
		for (i in 0...30000) {
			var d:Dynamic = h(i);
			var e:Dynamic = h(i * 7 + 3);
			dsum += d % 1000 + d / 3;
			dints = (dints + (d & 255) + (e | 0)) & 0xffffff;
			dbits = (dbits + (d & 255) + (e | 0)) & 0xffffff;
			if (d < e)
				dflags++;
			if (d == e)
				dflags += 100;
			var s:Dynamic = d + e;
			// Compiled code adds an Int and a Dynamic as Floats, so without an overflow
			if (Std.isOfType(s, Int) && s > -1000000000 && s < 1000000000) {
				dints = (dints + s) & 0xffffff;
				dtyped++;
			}
		}
		Sys.println('Dynamic results ${num(dsum)} $dints $dflags $dbits $dtyped');

		// A Dynamic variable stepping through Ints, then Floats
		var acc:Dynamic = 0;
		var t = 0.0;
		for (i in 0...20000) {
			acc = acc + (i & 3);
			t += acc % 97;
			if (acc > 10000)
				acc = 0.5;
		}
		Sys.println('accumulated ${boxed(acc)} ${num(t)}');
	}
}
