// A script closure copies the variables it captures out of the frame that makes
// it, and into the frame of each call of it, one by one, each at its own offset
// in the closure and in the frame. Every kind and size of capture, at offsets
// that differ between the two, written by the closure and by the code that made
// it, nested, made in a loop, of a method, and after a collection, called by the
// script directly, through a Dynamic, by reflection and from host code.
// The same closures run compiled into the host, then as a script with the JIT
// off and on, and print the same lines each time.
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

// The same closures as Script.hx, compiled into the host
class CompiledPoint {
	public var x:Int;
	public var y:Float;

	public function new(x:Int, y:Float) {
		this.x = x;
		this.y = y;
	}
}

class CompiledHolder {
	public var base = 100;
	public var name = "holder";

	public function new() {}

	// A closure made in a method captures this with the method's own variables
	public function maker(step:Int):Int->String {
		var scale = 2.5;
		return function(k:Int):String {
			var before = k + step;
			base += step;
			return '$name $before $base ${k * scale}';
		};
	}
}

class Compiled {
	// A capture of each kind, each first read after variables of the closure's
	// own, so it sits at another offset in the frame than in the closure
	static function kinds(i:Int, f:Float, b:Bool, s:String, a:Array<Int>, d:Dynamic, p:CompiledPoint, l:haxe.Int64, g:cpp.Float32):Int->String {
		return function(k:Int):String {
			var first = k * 3;
			var text = s + k;
			var second = f * k;
			var flag = b && k % 2 == 0;
			var item = a[k % a.length];
			var third = i + k;
			return '$first $text $second $flag $item $third $d ${p.x} ${p.y} ${l + k} ${g * k}';
		};
	}

	// Twelve captures with Ints between the wider ones, so most of them sit at odd
	// multiples of 4
	static function many(n:Int):Int->Int {
		var a = n, b = n * 1.5, c = n + 1, d = "d" + n, e = n + 2, f = [n, n + 1];
		var g = n + 3, h = n * 0.25, i = n + 4, j:Dynamic = n + 5, k = n + 6, m = new CompiledPoint(n, n * 2.0);
		return function(x:Int):Int {
			var local = x * 7;
			return local + a + Std.int(b) + c + d.length + e + f[1] + g + Std.int(h * 4) + i + (j : Int) + k + m.x + Std.int(m.y);
		};
	}

	public static function run() {
		var point = new CompiledPoint(7, 0.5);
		var ofKinds = kinds(3, 1.25, true, "s", [10, 20, 30], "dyn", point, haxe.Int64.make(1, 2), 0.75);
		Sys.println('kinds direct ${ofKinds(0)} | ${ofKinds(5)}');
		var asDynamic:Dynamic = ofKinds;
		Sys.println('kinds through a dynamic ${asDynamic(4)}');
		Sys.println('kinds by reflection ${Reflect.callMethod(null, ofKinds, [2])}');
		Sys.println('kinds from the host ${HostRunner.texts(3, ofKinds)}');

		var wide = many(10);
		var total = 0;
		for (x in 0...100)
			total += wide(x);
		Sys.println('many direct $total, from the host ${HostRunner.sum(100, wide)}');

		// Captures the closure writes, and the code that made it after it
		var count = 0;
		var log = "";
		var weight = 0.5;
		var bump = function(x:Int):Int {
			count += x;
			log += x;
			weight *= 2;
			return count;
		};
		for (x in 0...4)
			bump(x);
		count += 100;
		Sys.println('written ${bump(1)} $count $log $weight, from the host ${HostRunner.sum(3, bump)} $count $log $weight');

		// A closure with no captures, and one returning Void from the host
		var sink = 0;
		var step = 3;
		HostRunner.each(5, function(x:Int):Void sink += x * step);
		Sys.println('void from the host $sink, none captured ${HostRunner.sum(4, x -> x * 2)}');
		var scale = 0.5;
		Sys.println('floats from the host ${HostRunner.floats(x -> x * scale + step)}');

		// A closure made inside a closure, capturing from both
		var outer = 5;
		var nest = function(a:Int):Int->Int {
			var mid = a * 10;
			return function(b:Int):Int return outer + mid + a + b;
		};
		var inner = nest(2);
		Sys.println('nested ${inner(1)} ${HostRunner.sum(4, inner)} ${nest(3)(4)}');

		// Closures made in a loop, each with its own captures
		var made = [
			for (k in 0...6) {
				var label = "c" + k;
				var half = k * 0.5;
				(x:Int) -> '$label:${x * k}:${half * x}';
			}
		];
		Sys.println('made in a loop ${[for (m in made) m(3)].join(" ")}, from the host ${HostRunner.texts(2, made[4])}');

		// A closure of a method
		var holder = new CompiledHolder();
		var fromMethod = holder.maker(3);
		Sys.println('method ${fromMethod(1)}, from the host ${HostRunner.texts(2, fromMethod)}, base ${holder.base}');

		// Captures still right after a collection
		var kept = [for (k in 0...2000) many(k)];
		cpp.vm.Gc.run(true);
		var check = 0;
		for (k in 0...kept.length)
			check += kept[k](k);
		Sys.println('after a collection $check');
	}
}
