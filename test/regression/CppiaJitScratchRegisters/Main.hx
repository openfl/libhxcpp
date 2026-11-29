// Under the JIT, a function declares the scratch registers it uses, those the
// arguments of its native calls go in among them, and no more: sljit keeps the
// shadow space a call wants on 64-bit Windows in every frame itself. The rest
// are saved registers for its locals, which stay right across host methods and
// statics taking their arguments in registers, a host throwing, script calls
// and recursion.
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
	public static function run() {
		var host = new HostMath();
		Sys.println('host methods ${hostMethods(host, 20)} ${host.calls}');
		Sys.println('host statics ${hostStatics(15)}');
		Sys.println('host throws ${hostThrows(host, 16)}');
		Sys.println('no calls ${noCalls(40)}');
		Sys.println('script calls ${scriptCalls(12)}');
		Sys.println('recursion ${recurse(host, 25)}');
	}

	// Locals in every saved register the platform leaves, live across each call
	static function hostMethods(host:HostMath, n:Int):String {
		var a = 1, b = 2, c = 3, d = 4, e = 5, g = 6, h = 7;
		var x = 0.5, y = 1.5, z = 2.5;
		var out:Array<Float> = [];
		for (i in 0...n) {
			var m = host.mix(a + i, x, b);
			var t = host.three(c, d + i, e);
			var f = host.floats(y, z, x + i);
			a = (a * 3 + t) & 0xffff;
			b = (b + Std.int(m)) & 0xfff;
			c = (c ^ a) % 13;
			d += e;
			e = (e * 7 + g) % 101;
			g ^= h;
			h += i;
			x = x * 0.5 + m * 0.001;
			y += f * 0.01;
			z -= x;
			out.push(m);
			out.push(t);
			out.push(f);
		}
		return '$a $b $c $d $e $g $h $x $y $z ${out.join(",")}';
	}

	static function hostStatics(n:Int):String {
		var a = 3, b = 5, c = 7, d = 11, e = 13;
		var f = 0.25, g = 0.75;
		var out:Array<Float> = [];
		for (i in 0...n) {
			var four = HostMath.four(a, b + i, c, d);
			var five = HostMath.five(e, f, a + b, g, i);
			a = (a + four) & 0x3ff;
			b = (b * 5 + 1) & 0x3ff;
			c ^= four & 0xff;
			d = (d + c) % 97;
			e = (e * 3 + i) % 89;
			f += five * 0.001;
			g = g * 0.9 + f;
			out.push(four);
			out.push(five);
		}
		return '$a $b $c $d $e $f $g ${out.join(",")}';
	}

	static function hostThrows(host:HostMath, n:Int):String {
		var a = 0, b = 1, c = 2;
		var x = 0.5;
		var out = [];
		for (i in 0...n) {
			try {
				a = i;
				x += 0.25;
				b += host.three(a, b & 7, c);
				c = (c + b) % 17;
			} catch (e:String) {
				out.push('$e:$a:$b:$c:$x');
				b = -b;
			}
		}
		return '$a $b $c $x ${out.join(",")}';
	}

	// No call, so the scratch registers are only what the arithmetic needs
	static function noCalls(n:Int):String {
		var a = 1, b = 2, c = 3, d = 4, e = 5, g = 6, h = 7, k = 8;
		var x = 1.0, y = 2.0, z = 3.0, w = 4.0;
		for (i in 0...n) {
			a += b;
			b ^= c << 1;
			c = (c + d) & 0xff;
			d -= e;
			e = (e * 3) & 0xfff;
			g += h ^ k;
			h = (h + a) & 0xffff;
			k += i;
			x = x * 0.5 + y;
			y -= z * 0.25;
			z += w;
			w = w * 0.75 + i;
		}
		return '$a $b $c $d $e $g $h $k $x $y $z $w';
	}

	static function add3(a:Int, b:Int, c:Int):Int {
		return a + b * 3 + c * 7;
	}

	static function scriptCalls(n:Int):String {
		var a = 1, b = 2, c = 3, d = 4, e = 5;
		var x = 0.5;
		for (i in 0...n) {
			a = add3(a, b, c) & 0xffff;
			b = add3(b, c, d) & 0xfff;
			c = add3(c, d, e) % 1000;
			d += a ^ b;
			e = (e + c) % 77;
			x += Math.sqrt(a + b) + Math.abs(x - c);
		}
		return '$a $b $c $d $e $x';
	}

	static function recurse(host:HostMath, n:Int):Float {
		var a = n * 3;
		var b = n + 7;
		var x = n * 0.5;
		if (n == 0)
			return host.mix(a, x, b);
		var below = recurse(host, n - 1);
		var t = host.three(a & 7, b & 7, n & 7);
		return below + a - b + x + t * 0.001;
	}
}
