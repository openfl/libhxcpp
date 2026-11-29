// Under the JIT, a function's own Int and Float locals that no closure shares
// and that it uses most, more so in loops, live in saved registers instead of
// frame slots, as many as the platform leaves free. A compound assignment works
// on the register in place unless finding its value writes the same local.
// None does under the debugger, which reads the frame.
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
enum CompiledHolder {
	Hold(v:Dynamic);
	HoldF(f:Float);
	HoldI(i:Int);
}

class CompiledWalker {
	public var steps = 0;
	public var scale = 1.5;

	public function new() {}

	public function walk(n:Int):Float {
		var here = 0.0;
		var count = 0;
		for (i in 0...n) {
			here += scale * i;
			count++;
			steps += count & 3;
		}
		return here + count;
	}
}

class Compiled {
	public static function run() {
		Sys.println('loops ${loops(1000)}');
		Sys.println('nested ${nested(30)}');
		Sys.println('break and continue ${breakContinue(200)}');
		Sys.println('throws ${throws()}');
		Sys.println('switch ${switches(40)}');
		Sys.println('across calls ${acrossCalls(50)}');
		Sys.println('recursion ${fib(18)} ${sumTo(300)} ${depthSum(60)}');
		Sys.println('more locals than registers ${many(100)}');
		Sys.println('captured ${captured(20)}');
		Sys.println('compound ${compound(7)}');
		Sys.println('value writes the target ${selfWrites(3)}');
		Sys.println('crements ${crements(9)}');
		Sys.println('conversions ${conversions(25)}');
		Sys.println('enum parameters ${enumParams()}');
		Sys.println('local function ${localFunction(40)}');
		var walker = new CompiledWalker();
		Sys.println('member ${walker.walk(30)} ${walker.steps}');
		Sys.println('declared in a loop ${declaredInLoop(12)}');
	}

	static function loops(n:Int):String {
		var sum = 0;
		var prod = 1.0;
		var acc = 0.5;
		var i = 0;
		while (i < n) {
			sum += i * 3;
			prod = prod * 1.001 + 0.25;
			acc += i / 7;
			i++;
		}
		for (k in 0...n)
			sum ^= k << 2;
		var x = 0.5;
		while (x < 1000.0)
			x = x * 1.7 + 1;
		return '$sum $prod $acc $i $x';
	}

	static function nested(n:Int):String {
		var total = 0;
		var weight = 0.0;
		for (a in 0...n) {
			var row = 0;
			for (b in 0...n) {
				var cell = a * b - (a ^ b);
				row += cell;
				weight += cell * 0.5;
			}
			total += row & 0xffff;
		}
		return '$total $weight';
	}

	static function breakContinue(n:Int):String {
		var kept = 0;
		var skipped = 0;
		var f = 0.0;
		var i = 0;
		while (true) {
			i++;
			if (i % 3 == 0) {
				skipped++;
				continue;
			}
			if (i > n)
				break;
			kept += i;
			f += 0.5;
		}
		var found = -1;
		for (a in 0...20) {
			for (b in 0...20) {
				if (a * b == 77) {
					found = a * 100 + b;
					break;
				}
			}
			if (found >= 0)
				break;
		}
		return '$kept $skipped $f $i $found';
	}

	static function scriptCheck(x:Int):Int {
		if (x % 4 == 3)
			throw 'script $x';
		return x * 2;
	}

	static function throws():String {
		var written = 0;
		var f = 0.25;
		var caught = [];
		for (k in 0...10) {
			try {
				written = k;
				f = k * 0.5;
				written += HostOps.check(k);
				f += 1;
				written += scriptCheck(k);
				f += 2;
			} catch (e:String) {
				caught.push('$e:$written:$f');
				written = -written;
			}
		}
		var codes = 0;
		for (k in 0...5) {
			try {
				codes += 1000;
				HostOps.throwInt(k);
				codes = -1;
			} catch (e:Int) {
				codes = codes * 10 + e;
				e += 3;
				codes += e;
			}
		}
		return '${caught.join(",")} $written $f $codes';
	}

	static function switches(n:Int):String {
		var a = 0;
		var b = 0;
		var c = 0.0;
		for (i in 0...n) {
			switch (i % 5) {
				case 0:
					a += i;
				case 1 | 2:
					b += i * 2;
				case 3:
					c += i / 4;
				default:
					a -= 1;
					c -= 0.5;
			}
			var v = switch (i & 3) {
				case 0: 10;
				case 1: 20;
				case 2: i;
				default: -i;
			};
			b += v;
		}
		return '$a $b $c';
	}

	static function acrossCalls(n:Int):String {
		var sum = 0;
		var f = 1.5;
		var g = 0.0;
		var parts = [];
		for (i in 0...n) {
			var before = sum;
			f = Math.sqrt(f + i);
			g += HostOps.scale(f, i);
			sum += Std.int(f * 10) + Std.string(i).length;
			parts.push(i);
			if (sum - before < 0)
				sum = -1;
		}
		return '$sum ${Std.int(g)} ${Math.round(f * 1000)} ${parts.length} $g';
	}

	static function fib(n:Int):Int {
		var a = n - 1;
		var b = n - 2;
		if (n < 2)
			return n;
		var r = fib(a) + fib(b);
		var check = a + b;
		return r + (check - (2 * n - 3));
	}

	static function sumTo(n:Int):Float {
		var half = n * 0.5;
		if (n == 0)
			return 0;
		var rest = sumTo(n - 1);
		return rest + half * 2;
	}

	static function depthSum(n:Int):Int {
		var local = 0;
		for (i in 0...n)
			local += i;
		var below = n > 0 ? depthSum(n - 1) : 0;
		for (i in 0...3)
			local += below;
		return local % 100000;
	}

	static function many(n:Int):String {
		var i0 = 0, i1 = 1, i2 = 2, i3 = 3, i4 = 4, i5 = 5, i6 = 6, i7 = 7, i8 = 8, i9 = 9;
		var f0 = 0.5, f1 = 1.5, f2 = 2.5, f3 = 3.5, f4 = 4.5, f5 = 5.5;
		var f6 = 6.5, f7 = 7.5, f8 = 8.5, f9 = 9.5, f10 = 10.5, f11 = 11.5;
		for (k in 0...n) {
			i0 += k;
			i1 ^= i0;
			i2 += i1 & 255;
			i3 = (i3 * 3 + i2) & 0xfff;
			i4 -= i3;
			i5 += i4 >> 2;
			i6 |= i5 & 7;
			i7 += i6;
			i8 = (i8 + i7) & 0xffff;
			i9 += i8 % 7;
			f0 += k;
			f1 = f1 * 0.5 + f0;
			f2 += f1 / 3;
			f3 -= f2 * 0.1;
			f4 += f3;
			f5 = f4 - f5;
			f6 += f5 * f5 * 0.001;
			f7 += f6;
			f8 = f7 / (f8 + 1);
			f9 += f8;
			f10 -= f9 * 0.01;
			f11 += f10 + k;
		}
		return '$i0 $i1 $i2 $i3 $i4 $i5 $i6 $i7 $i8 $i9 $f0 $f1 $f2 $f3 $f4 $f5 $f6 $f7 $f8 $f9 $f10 $f11';
	}

	static function captured(n:Int):String {
		var scale = 3;
		var offset = 0.25;
		var times = (x:Int) -> x * scale + offset;
		var shared = 0;
		var sharedF = 0.5;
		var bump = function(k:Int) {
			shared += k;
			sharedF *= 1.01;
			return shared;
		};
		var own = 0;
		var ownF = 0.5;
		for (i in 0...n) {
			own += bump(i) & 0xff;
			own += i * scale;
			ownF += sharedF + times(i) + offset;
			shared -= 1;
			own += shared;
		}
		return '$shared $own ${Std.int(sharedF * 1000)} $ownF';
	}

	static function compound(seed:Int):String {
		var a = seed;
		var b = seed * 3;
		var x = seed * 0.5;
		var y = 1.0;
		var out = [];
		for (k in 1...6) {
			a += k;
			b -= a;
			a *= 3;
			b ^= a;
			a &= 0xffff;
			b |= k;
			a <<= 1;
			b >>= 1;
			a >>>= 1;
			b %= 1000;
			x += k;
			y -= x;
			x *= 1.5;
			y /= 2;
			x %= 100;
			out.push(a + b);
			var v = (a += 2) + (b -= 1);
			var w = (x *= 0.5) + (y += 1);
			out.push(v);
			out.push(Std.int(w * 100));
		}
		return '$a $b $x $y ${out.join(",")}';
	}

	@:analyzer(ignore)
	static function selfWrites(seed:Int):String {
		var a = seed;
		var x = seed * 1.0;
		var trail = [];
		var m = 1;
		for (k in 0...4) {
			// C++ finds the value first, so the target's old value is read here
			var oldA = a;
			a = oldA + (a = k + 10);
			var oldX = x;
			x = oldX * (x = k + 2.0);
			var oldM = m;
			m = oldM | ((m = k * 3) << 4);
			trail.push(a);
			trail.push(m);
		}
		return '$a $x $m ${trail.join(",")}';
	}

	static function crements(n:Int):String {
		var i = 0;
		var j = n;
		var f = 0.5;
		var g = 10.0;
		var trail = [];
		while (i < n) {
			trail.push(i++);
			trail.push(--j);
			trail.push(Std.int(f++ * 10));
			trail.push(Std.int(--g));
			++i;
			j--;
			g -= 0.25;
		}
		return '$i $j $f $g ${trail.join(",")}';
	}

	static function conversions(n:Int):String {
		var total = 0.0;
		var ints = 0;
		var ratio = 0.0;
		for (i in 1...n) {
			var f:Float = i;
			ratio = i / 3;
			ints += Std.int(ratio * 7);
			total += f * ratio - ints;
			var back:Int = Std.int(total) % 1000;
			ints ^= back;
			var d:Dynamic = i * 2;
			var fromDyn:Float = d;
			var intFromDyn:Int = d;
			total += fromDyn - intFromDyn * 0.5;
		}
		return '$total $ints $ratio';
	}

	static function enumParams():String {
		var values = [HoldF(1.5), Hold(2), Hold(2.5), HoldI(4), Type.createEnum(CompiledHolder, "HoldF", [3.25]), Type.createEnum(CompiledHolder, "HoldF", [7])];
		var total = 0.0;
		var count = 0;
		for (round in 0...3)
			for (v in values) {
				var f:Float = switch (v) {
					case HoldF(f): f;
					case Hold(d): d;
					case HoldI(i): i;
				};
				total += f * (round + 1);
				count++;
			}
		return '$total $count';
	}

	static function localFunction(n:Int):String {
		var inner = function(m:Int):Float {
			var s = 0;
			var t = 0.5;
			for (i in 0...m) {
				s += i;
				t *= 1.01;
			}
			return s + t;
		};
		var total = 0.0;
		for (i in 0...n)
			total += inner(i);
		return '$total';
	}

	static function declaredInLoop(n:Int):String {
		var all = [];
		for (i in 0...n) {
			var t:Int;
			var u:Float;
			if (i % 3 == 0) {
				t = i * 2;
				u = i / 2;
			} else {
				t = -i;
				u = i * 0.25;
			}
			var w = 0;
			w += t;
			all.push(w + Std.int(u * 4));
		}
		return all.join(",");
	}
}
