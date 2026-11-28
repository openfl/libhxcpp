class Counter {
	public var total = 0;

	public function new() {}

	public function add(x:Int):Int {
		total += x;
		return total;
	}
}

class Script {
	static function describe(d:Dynamic):String {
		var kind = if (d == null) "null" else if (Std.isOfType(d, Bool)) "Bool" else if (Std.isOfType(d, Int)) "Int" else
			if (Std.isOfType(d, Float)) "Float" else if (Std.isOfType(d, String)) "String" else "other";
		return '$d $kind';
	}

	static function twice(x:Int):Int
		return x * 2;

	static function main() {
		var bias = 7;
		HostCalls.ints("ints", x -> {
			bias = (bias + 3) & 1023;
			return (x & 1023) + bias;
		});
		HostCalls.ints("ints negated", x -> -x);
		var counter = new Counter();
		HostCalls.ints("ints bound", counter.add);
		HostCalls.ints("ints static", twice);
		HostCalls.floats(x -> x * 2);
		HostCalls.bools(b -> !b);
		HostCalls.dynamics(d -> describe(d));
		HostCalls.nullables(x -> x == null ? "none" : "" + (x + 1));
		HostCalls.strings((i, s) -> i + ":" + s);
		HostCalls.defaults(function(a:Int, b:Int = 7):String return a * 10 + b + "");
		HostCalls.mixed((i:Int, x:Float, b:Bool, s:String, d:Dynamic) -> '$i $x $b $s ${describe(d)}');
		HostCalls.five((a:Int, b:Float, c:Int, d:Bool, e:Int) -> a + b * 10 + c * 100 + (d ? 1000 : 0) + e * 10000);
		HostCalls.six((a, b, c, d, e, f) -> a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6);
		HostCalls.float32((i:Int, x:Float) -> i + " " + x);
		HostCalls.arrays((i:Int, a:Array<Int>) -> i * 100 + a.length * 10 + a[2]);
		HostCalls.objects((a:Array<Int>, s:String) -> a[1] * 10 + s.length);
		var seen = 0;
		HostCalls.voids(i -> {
			seen += i;
		});
		Sys.println('voids $seen');
		HostCalls.results(i -> i > 3, i -> i * 1.5, i -> "s" + i, i -> (i * 1.5 : Dynamic));
		HostCalls.anyTypes("any Int", (x:Int) -> x + 1);
		HostCalls.anyTypes("any Float", (x:Float) -> x / 2);
		HostCalls.anyTypes("any Bool", (b:Bool) -> b ? "yes" : "no");
		HostCalls.anyTypes("any String", (s:String) -> s + "!");
		HostCalls.anyTypes("any Dynamic", (d:Dynamic) -> describe(d));
		HostCalls.anyTypes("any Null<Int>", (x:Null<Int>) -> x == null ? "none" : "" + x);
		HostCalls.throws(x -> throw "boom " + x);
		HostCalls.nullFunction();
		Sys.println('twice ${HostCalls.twice(x -> HostCalls.twice(y -> y + x, x), 1)}');
		HostCalls.many((i:Int, s:String, d:Dynamic) -> s.length + d - i);
		HostCalls.numberTypes(x -> "" + (x + 1), x -> "" + x * 2, d -> describe(d));
		HostCalls.numberPairs((i:Int, d:Dynamic) -> i + " " + describe(d));
		HostCalls.stringsAlone(s -> s + "!", d -> describe(d));
		var fields = {cb: (x:Int) -> x * 7, both: (i:Int, x:Float) -> i + ":" + x};
		HostCalls.fieldCalls(fields, fields);
		HostCalls.typedResults(x -> x * 3, x -> x * 2, b -> b, s -> s + "!", i -> (i * 1.5 : Dynamic), () -> 42, i -> Sys.println('void got $i'),
			(a, b, c, d, e, f, g, h, k) -> a + b + c + d + e + f + g + h + k,
			(a:Int, b:Float, c:Bool, d:String, e:Int, f:Float, g:Int) -> '$a $b $c $d $e $f $g');
		// A compiled function value given more arguments than it takes throws, so this
		// one is for script closures only, which ignore the rest
		HostCalls.extraArguments((x:Int) -> x + 1);
	}
}
