// Under the JIT, an operator whose right operand takes no code to find, a
// constant or an Int or Float local or field of this, reads its operands where
// they are, the left found into a scratch register if it needs code, instead of
// putting each in a temporary first, and a compound assignment reads such a
// value in place. Anything else on the right is found the general way.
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
class CompiledBody {
	public var x = 0.0;
	public var count = 0;

	public function new() {}

	public function move(steps:Int):String {
		var trail = [];
		for (i in 0...steps) {
			x = x * 0.5 + i;
			count = count * 3 + i & 0xffff;
			trail.push(Std.int(x * count) % 1000);
			trail.push(count - i);
			if (x > count)
				trail.push(1);
			if (count < x * 2)
				trail.push(2);
		}
		return '$x $count ${trail.join(",")}';
	}
}

class Compiled {
	static var shared = 7;

	public static function run() {
		Sys.println('ints ${ints(23)}');
		Sys.println('floats ${floats(23)}');
		Sys.println('shifts ${shifts(5)}');
		Sys.println('compares ${compares(8)}');
		Sys.println('float compares ${floatCompares(0.5)}');
		Sys.println('mixed ${mixed(9)}');
		Sys.println('left writes the right ${leftWrites(4)}');
		Sys.println('right writes the left ${rightWrites(4)}');
		Sys.println('across code ${acrossCode(5)}');
		Sys.println('in the frame ${inFrame(6)}');
		Sys.println('compound ${compound(5)}');
		Sys.println('fields ${new CompiledBody().move(12)}');
		Sys.println('statics ${statics(6)}');
	}

	static function ints(n:Int):String {
		var out = [];
		var a = n;
		var b = 3;
		for (k in 0...4) {
			out.push(a + 5);
			out.push(5 + a);
			out.push(a - 7);
			out.push(7 - a);
			out.push(a * 13);
			out.push(13 * a);
			out.push(a + b);
			out.push(a - b);
			out.push(a * b);
			out.push(a & 0xf0);
			out.push(0xf0 | a);
			out.push(a ^ b);
			out.push((a * b + k) & 255);
			out.push(a * 2147483647);
			out.push(-2147483648 - a);
			a = (a * 7 + b) % 1000;
			b += k;
		}
		return out.join(",");
	}

	static function floats(n:Int):String {
		var out = [];
		var x = n * 0.25;
		var y = 1.5;
		for (k in 0...4) {
			out.push(x + 0.5);
			out.push(0.5 + x);
			out.push(x - 2.25);
			out.push(2.25 - x);
			out.push(x * 0.125);
			out.push(3.0 * x);
			out.push(x / 4);
			out.push(1 / x);
			out.push(x / y);
			out.push(x + y);
			out.push(x * y - y);
			out.push(x * 2 + y * 3);
			x = x * 1.5 - y;
			y += 0.75;
		}
		return out.join(",");
	}

	static function shifts(n:Int):String {
		var out = [];
		var v = n;
		var s = 3;
		for (k in 0...3) {
			out.push(v << 2);
			out.push(v >> 1);
			out.push(v >>> 1);
			out.push(-v >> 1);
			out.push(-v >>> 28);
			out.push(1 << (v & 31));
			out.push(v << s);
			out.push(-1024 >> s);
			out.push(-1024 >>> s);
			v = v * 5 + 1;
			s++;
		}
		return out.join(",");
	}

	static function compares(n:Int):String {
		var out = [];
		var a = n;
		var b = 5;
		for (k in 0...12) {
			var bits = 0;
			if (a < 6) bits |= 1;
			if (6 < a) bits |= 2;
			if (a <= b) bits |= 4;
			if (a >= b + 1) bits |= 8;
			if (a == 7) bits |= 16;
			if (7 != a) bits |= 32;
			if ((a & 1) == 0) bits |= 64;
			if (a * 2 > b * 3) bits |= 128;
			out.push(bits);
			a--;
			b = (b + k) % 9;
		}
		var count = 0;
		var i = 0;
		while (i < n * 3)
			count += i++;
		var j = 100;
		while (0 < j)
			j -= 7;
		return '${out.join(",")} $count $i $j';
	}

	static function floatCompares(start:Float):String {
		var out = [];
		var nan = Math.NaN;
		var x = start;
		var y = 2.0;
		for (k in 0...6) {
			var bits = 0;
			if (x < 1.0) bits |= 1;
			if (1.0 < x) bits |= 2;
			if (x <= y) bits |= 4;
			if (x >= 1.5) bits |= 8;
			if (x == 1.5) bits |= 16;
			if (x != y) bits |= 32;
			if (nan < x) bits |= 64;
			if (x != nan) bits |= 128;
			if (nan == nan) bits |= 256;
			if (!(nan >= 1.0)) bits |= 512;
			out.push(bits);
			x += 0.5;
			y -= 0.25;
		}
		var steps = 0;
		var f = 0.0;
		while (f < 10.0) {
			f += 0.75;
			steps++;
		}
		return '${out.join(",")} $steps $f';
	}

	static function mixed(n:Int):String {
		var out = [];
		var i = n;
		var f = 0.5;
		for (k in 0...4) {
			out.push(i * 0.5);
			out.push(0.5 * i);
			out.push(i / 2);
			out.push(2 / i);
			out.push(i + f);
			out.push(f + i);
			out.push(f * i - i);
			out.push(Std.int(f * 10) + i);
			out.push(i / f);
			i = i * 3 + 1;
			f *= 1.5;
		}
		return out.join(",");
	}

	// The analyzer keeps Haxe's order of evaluation, which C++ alone does not
	static function leftWrites(n:Int):String {
		var out:Array<Float> = [];
		var a = n;
		var x = n * 0.5;
		for (k in 0...3) {
			out.push((a = k + 3) + a);
			out.push((a += 2) * a);
			out.push(a++ + a);
			out.push((x = k + 0.5) + x);
			out.push((x *= 2) - x);
			out.push(Std.int((x += 1) * x));
		}
		return '$a $x ${out.join(",")}';
	}

	static function rightWrites(n:Int):String {
		var out:Array<Float> = [];
		var a = n;
		var x = n * 0.5;
		for (k in 0...3) {
			out.push(a + (a = k + 3));
			out.push(a * (a += 2));
			out.push(a + a++);
			out.push(x + (x = k + 0.5));
			out.push(x - (x *= 2));
		}
		return '$a $x ${out.join(",")}';
	}

	static function twice(x:Int):Int {
		return x * 2;
	}

	// The right takes code to find, and writes no local
	static function acrossCode(n:Int):String {
		var out:Array<Float> = [];
		var a = n;
		var f = n * 0.5;
		var arr = [1, 2, 3, 4, 5];
		var i = 0;
		while (i < arr.length) {
			out.push(a + twice(i));
			out.push(a - arr[i]);
			out.push(f * Math.sqrt(i + 1));
			out.push(3 - twice(a));
			out.push(f - arr[i] * 0.5);
			if (a < twice(i))
				out.push(-1);
			if (f >= Math.sqrt(a))
				out.push(-2);
			var other = 0;
			out.push(a + (other = i * 3) + other);
			i++;
			a += 2;
		}
		return out.join(",");
	}

	// More locals than registers, so some stay in the frame
	static function inFrame(n:Int):String {
		var a0 = n, a1 = n + 1, a2 = n + 2, a3 = n + 3, a4 = n + 4, a5 = n + 5, a6 = n + 6, a7 = n + 7;
		var a8 = n + 8, a9 = n + 9, a10 = n + 10, a11 = n + 11;
		var f0 = n * 0.5, f1 = n * 1.5, f2 = n * 2.5, f3 = n * 3.5, f4 = n * 4.5, f5 = n * 5.5;
		var f6 = n * 6.5, f7 = n * 7.5, f8 = n * 8.5, f9 = n * 9.5, f10 = n * 10.5, f11 = n * 11.5;
		var out = [];
		for (k in 0...5) {
			a0 = a1 + a11;
			a1 = a2 - a10;
			a2 = a3 * a9 & 0xffff;
			a3 = a4 ^ a8;
			a4 = a5 + 3;
			a5 = 4 - a6;
			a6 = a7 << 1 & 0xfff;
			a7 = a8 | a0;
			a8 = a9 + a1;
			a9 = a10 - a2 & 0xfff;
			a10 = a11 * 3 & 0xfff;
			a11 = a0 + a5;
			f0 = f1 + f11;
			f1 = f2 - f10 * 0.5;
			f2 = f3 * f9 * 0.01;
			f3 = f4 / (f8 + 1);
			f4 = f5 + 3;
			f5 = 4 - f6;
			f6 = f7 * 0.5;
			f7 = f8 + f0;
			f8 = f9 - f1;
			f9 = f10 * 0.25;
			f10 = f11 / 3;
			f11 = f0 + f5;
			out.push(a0 + a3 + a6 + a9 + Std.int(f0 + f3 + f6 + f9));
			if (a11 > a0 && f11 < f0)
				out.push(-1);
		}
		return '$a0 $a1 $a2 $a3 $a4 $a5 $a6 $a7 $a8 $a9 $a10 $a11 $f0 $f1 $f2 $f3 $f4 $f5 $f6 $f7 $f8 $f9 $f10 $f11 ${out.join(",")}';
	}

	static function compound(n:Int):String {
		var a = n;
		var b = 2;
		var x = n * 1.0;
		var y = 0.5;
		var out = [];
		for (k in 0...4) {
			a += 3;
			a += b;
			a -= 1;
			a -= b;
			a *= 3;
			a *= b;
			a &= 0xfff;
			a |= b;
			a ^= 0x55;
			a <<= 1;
			a >>= b;
			a >>>= 1;
			x += 0.5;
			x += y;
			x -= 0.25;
			x -= y;
			x *= 1.5;
			x *= y;
			x /= 0.5;
			x /= y;
			out.push(a);
			out.push(Std.int(x * 1000));
			b = (b + 1) % 4;
			y += 0.5;
		}
		return '$a $x ${out.join(",")}';
	}

	static function statics(n:Int):String {
		var out = [];
		for (k in 0...n) {
			out.push(shared * 3 + k);
			shared = shared * 5 + 1 & 0xfff;
		}
		return out.join(",");
	}
}
