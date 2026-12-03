// A call of a script closure whose result is wanted as a Dynamic, as Haxe 4.3.7
// writes any closure call whose result is an operand of an operator or goes into
// a Dynamic, calls the closure's compiled code directly under the JIT when its
// function takes the arguments as they are, whatever it returns, and boxes the
// result as the general way boxes it. Results of every type, as Dynamic values
// and as operands, a closure whose function takes other arguments, and a
// recursive local function.
// The same calls run compiled into the host, then as a script with the JIT off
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

// The same calls as Script.hx, compiled into the host
class Compiled {
	public static function run() {
		var scale = 3;
		var ints = function(x:Int):Int return x * scale;
		var big = function(x:Int):Int return x * 100000 + 7;
		var floats = function(x:Int):Float return x * 0.5;
		var bools = function(x:Int):Bool return x % 2 == 0;
		var strings = function(x:Int):String return "s" + x;
		var arrays = function(x:Int):Array<Int> return [x, x + scale];
		var nullable = function(x:Int):Null<Int> return x > 2 ? x : null;

		// Results the call wants as Dynamic values
		var out:Array<Dynamic> = [];
		for (i in 0...5) {
			var d:Dynamic = ints(i);
			out.push(d);
			out.push(big(i));
			out.push(floats(i));
			out.push(bools(i));
			out.push(strings(i));
			out.push(arrays(i)[1]);
			out.push(nullable(i));
			out.push(Std.string(ints(i)));
		}
		Sys.println('as values $out');
		var kinds = [for (v in ([ints(2), floats(3), bools(4), strings(5)] : Array<Dynamic>)) Std.string(Type.typeof(v))];
		Sys.println('kinds $kinds');

		// Results that are operands of operators, enough calls to run jitted
		var t = 0;
		for (i in 0...2000) {
			var m:Int = ints(i) % 1000;
			t = (t + m) & 0xffff;
		}
		var f = 0.0;
		for (i in 0...2000)
			f += floats(i) * 2 - ints(i) / 4;
		var n = 0;
		for (i in 0...2000)
			if (bools(i))
				n += strings(i).length;
		Sys.println('as operands $t $f $n');

		// A closure whose function takes other arguments goes the general way
		var g:Dynamic = function(a:Float):Int return Std.int(a * 3);
		var h:Int->Int = g;
		var u = 0;
		for (i in 0...50)
			u += h(i) % 7;
		Sys.println('converted $u');

		// A recursive local function, its results added up
		var fib:Int->Int = null;
		fib = function(k:Int):Int return k < 2 ? k : fib(k - 1) + fib(k - 2);
		Sys.println('fib ${fib(20)}');
	}
}
