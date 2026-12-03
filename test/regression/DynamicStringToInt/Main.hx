// A String in a Dynamic, taken as an Int, is read as the C library's atoi reads
// it: spaces, a sign and decimal digits, and 0 if there are none. A number past
// an Int saturates to the Int range on every platform, as a decimal one does in
// Std.parseInt. It was atoi's, which is undefined there: MSVC's saturated,
// glibc's and Apple's wrapped, so "10000000000" gave 2147483647 on Windows and
// 1410065408 on Linux and macOS.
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

	// Each way of taking the Dynamic as an Int, which all give the same
	static function convert(s:String):Int {
		var d:Dynamic = s;
		var all = [viaLocal(d), viaArgument(d), viaField(d), viaArray(d), viaReturn(d)];
		for (r in all)
			if (r != all[0]) {
				Sys.stderr().writeString('"$s" converts differently: $all\n');
				allAgree = false;
			}
		return all[0];
	}

	static function claim(text:String, cases:Array<{s:String, i:Int}>) {
		var ok = true;
		for (c in cases) {
			var got = convert(c.s);
			if (got != c.i) {
				Sys.stderr().writeString('"${c.s}" gives $got, not ${c.i}\n');
				ok = false;
			}
		}
		Sys.println('$text: $ok');
	}

	public static function run() {
		allAgree = true;
		claim("a number in the Int range converts as written", [
			{s: "0", i: 0}, {s: "12", i: 12}, {s: "-7", i: -7}, {s: "007", i: 7},
			{s: "2147483647", i: 2147483647}, {s: "-2147483648", i: -2147483647 - 1}
		]);
		claim("spaces, a sign and text after the number are read as before", [
			{s: "  42", i: 42}, {s: "\t\n\r\x0B\x0C9", i: 9}, {s: "+5", i: 5}, {s: "12abc", i: 12},
			{s: "-3.75", i: -3}, {s: "1e3", i: 1}, {s: "- 4", i: 0}, {s: "+-4", i: 0}
		]);
		claim("a String with no number converts to 0", [
			{s: "", i: 0}, {s: " ", i: 0}, {s: "abc", i: 0}, {s: "-", i: 0}, {s: "x12", i: 0}
		]);
		claim("only decimal digits are read", [{s: "0x1F", i: 0}, {s: "0X10", i: 0}, {s: "1_000", i: 1}]);
		claim("a number past an Int saturates", [
			{s: "2147483648", i: 2147483647}, {s: "-2147483649", i: -2147483647 - 1},
			{s: "4294967296", i: 2147483647}, {s: "4294967297", i: 2147483647},
			{s: "10000000000", i: 2147483647}, {s: "-10000000000", i: -2147483647 - 1},
			{s: "21474836470", i: 2147483647}, {s: "9223372036854775808", i: 2147483647},
			{s: "99999999999999999999999999", i: 2147483647}, {s: "-99999999999999999999999999", i: -2147483647 - 1},
			{s: "  +3000000000xyz", i: 2147483647}
		]);
		claim("leading zeros do not count toward the range", [
			{s: "0000000000002147483647", i: 2147483647}, {s: "-000000000002147483648", i: -2147483647 - 1},
			{s: "00000000000000000000000012", i: 12}, {s: "00000000000000000000000000", i: 0}
		]);
		var big:Float = 1e10;
		var huge = haxe.Int64.make(1, 0);
		var max = 2147483647;
		claim("a String made from a number past an Int saturates", [
			{s: big + "null", i: 2147483647}, {s: "-" + big + "x", i: -2147483647 - 1},
			{s: Std.string(huge) + "x", i: 2147483647}, {s: "12" + max, i: 2147483647}
		]);
		claim("a UTF-16 String's number is read", [
			{s: "123é", i: 123}, {s: "-45€", i: -45}, {s: "é1", i: 0},
			{s: "１２", i: 0}, {s: "99999999999é", i: 2147483647}
		]);
		Sys.println('every way of taking a Dynamic as an Int agrees: $allAgree');
	}
}
