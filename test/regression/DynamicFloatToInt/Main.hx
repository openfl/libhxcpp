// A Float in a Dynamic, taken as an Int, gives what Std.int gives: truncated in
// the Int range, wrapped through 64 bits past it, and 0 for NaN, the
// infinities and anything past 64 bits. It was a plain (int) cast past the
// range, where x86 gives -2147483648 and arm64 saturates, and under the JIT a
// hardware conversion, so 1e10 gave -2147483648 on Windows and Linux and
// 2147483647 on macOS. The same holds for a Float field of a Dynamic object, a
// Dynamic sum and a bit operation on a Dynamic.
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
class CompiledHolder {
	public var value:Int = 0;

	public function new() {}
}

class Compiled {
	static var allAgree = true;
	static var zero:Dynamic = 0;

	static function viaLocal(d:Dynamic):Int {
		var i:Int = d;
		return i;
	}

	static function takeInt(i:Int):Int
		return i;

	static function viaArgument(d:Dynamic):Int
		return takeInt(d);

	static function viaField(d:Dynamic):Int {
		var h = new CompiledHolder();
		h.value = d;
		return h.value;
	}

	static function viaArray(d:Dynamic):Int {
		var a:Array<Int> = [0];
		a[0] = d;
		return a[0];
	}

	static function viaReturn(d:Dynamic):Int
		return d;

	static function viaObjectField(x:Float):Int {
		var o:Dynamic = {v: x};
		var i:Int = o.v;
		return i;
	}

	static function viaSum(d:Dynamic):Int {
		var i:Int = d + zero;
		return i;
	}

	static function viaBits(d:Dynamic):Int
		return d | 0;

	// Each way of taking the Float as an Int, which all give the same
	static function convert(x:Float):Int {
		var d:Dynamic = x;
		var all = [
			viaLocal(d), viaArgument(d), viaField(d), viaArray(d), viaReturn(d),
			viaObjectField(x), viaSum(d), viaBits(d)
		];
		for (r in all)
			if (r != all[0]) {
				Sys.stderr().writeString('$x converts differently: $all\n');
				allAgree = false;
			}
		return all[0];
	}

	static function claim(text:String, cases:Array<{x:Float, i:Int}>) {
		var ok = true;
		for (c in cases) {
			var got = convert(c.x);
			var std = Std.int(c.x);
			if (got != c.i || std != c.i) {
				Sys.stderr().writeString('${c.x} gives $got, and Std.int $std, not ${c.i}\n');
				ok = false;
			}
		}
		Sys.println('$text: $ok');
	}

	public static function run() {
		allAgree = true;
		claim("a Float in the Int range truncates toward 0", [
			{x: 0.0, i: 0}, {x: 1.5, i: 1}, {x: -1.5, i: -1}, {x: 0.999, i: 0}, {x: -0.999, i: 0},
			{x: 1023.75, i: 1023}, {x: 123456789.9, i: 123456789}, {x: 2147483647.0, i: 2147483647},
			{x: 2147483647.5, i: 2147483647}, {x: -2147483647.75, i: -2147483647}, {x: -2147483648.0, i: -2147483647 - 1}
		]);
		claim("a Float past an Int wraps through 64 bits", [
			{x: 2147483648.0, i: -2147483647 - 1}, {x: -2147483649.0, i: 2147483647},
			{x: -2147483648.5, i: -2147483647 - 1}, {x: 4294967296.0, i: 0}, {x: 4294967297.5, i: 1},
			{x: -4294967297.0, i: -1}, {x: 1e10, i: 1410065408}, {x: -1e10, i: -1410065408},
			{x: -3e9, i: 1294967296}, {x: 6e9, i: 1705032704}, {x: 9.2e18, i: -1650982912},
			{x: -9.2e18, i: 1650982912}, {x: 4503599627370497.0, i: 1}
		]);
		claim("a Float past 64 bits gives 0", [
			{x: 9223372036854775808.0, i: 0}, {x: -9223372036854775809e3, i: 0}, {x: 1e19, i: 0},
			{x: -1e19, i: 0}, {x: 1e300, i: 0}, {x: -1e300, i: 0}
		]);
		claim("NaN and the infinities give 0", [
			{x: Math.NaN, i: 0}, {x: Math.POSITIVE_INFINITY, i: 0}, {x: Math.NEGATIVE_INFINITY, i: 0}
		]);
		claim("negative zero and the smallest Float give 0", [{x: -1 / Math.POSITIVE_INFINITY, i: 0}, {x: 5e-324, i: 0}]);
		Sys.println('every way of taking a Dynamic Float as an Int agrees: $allAgree');
	}
}
