// The interpreter read an element of an Array<Dynamic> as an Int wherever it
// wanted a Float: 3.5 added to a Float local gave 3, and a whole Float past the
// Int range lost its value. The JIT and compiled code read the Float. So did
// reads with a cast to Float around them. Every line here holds what a script
// must get, interpreted and jitted alike.
class Script {
	static var field:Float = 0.0;
	static var total:Float = 0.0;

	static function take(f:Float):Float {
		return f;
	}

	static function give(a:Array<Dynamic>, i:Int):Float {
		return a[i];
	}

	static function main() {
		// An Int, a Float, a whole Float, a negative Float, and a whole Float
		// just past the largest Int
		var a:Array<Dynamic> = [1, 3.5, 2.0, -2.5, 2147483648.0];

		for (i in 0...a.length) {
			var added = 0.0;
			added += a[i];
			var declared:Float = a[i];
			var assigned = 0.0;
			assigned = a[i];
			field = a[i];
			total = 0.0;
			total += a[i];
			Sys.println(i + ": += " + added + ", var " + declared + ", = " + assigned + ", field " + field + ", field += " + total
				+ ", argument " + take(a[i]) + ", return " + give(a, i) + ", times 2.0 " + (a[i] * 2.0));
		}

		var sum = 0.0;
		for (i in 0...a.length)
			sum += a[i];
		Sys.println("sum " + sum);

		var sum2 = 0.0;
		var k = 0;
		while (k < a.length) {
			sum2 += a[k];
			k++;
		}
		Sys.println("while sum " + sum2);

		// The results of the other calls that give an element
		var b:Array<Dynamic> = [3.5, 1, 2147483648.0];
		var popped = 0.0;
		popped += b.pop();
		var shifted = 0.0;
		shifted += b.shift();
		Sys.println("pop " + popped + ", shift " + shifted + ", left " + b);

		// A null read as a Float is 0, as compiled code has it
		var n:Array<Dynamic> = [null];
		var fromNull = 0.5;
		fromNull += n[0];
		n.pop();
		var fromEmpty = 0.5;
		fromEmpty += n.pop();
		Sys.println("null " + fromNull + ", empty pop " + fromEmpty);

		var c:Array<Dynamic> = [0];
		var stored = 0.0;
		stored += (c[0] = 2.5);
		var compound = 0.0;
		compound += (c[0] += 1.25);
		var postInc = 0.0;
		postInc += c[0]++;
		var preInc = 0.0;
		preInc += ++c[0];
		var postDec = 0.0;
		postDec += c[0]--;
		var preDec = 0.0;
		preDec += --c[0];
		Sys.println("store " + stored + ", += " + compound + ", a++ " + postInc + ", ++a " + preInc + ", a-- " + postDec + ", --a " + preDec
			+ ", left " + c[0]);

		// Calls whose result is an Int, read as a Float
		var d:Array<Dynamic> = [3.5, "x", 3.5];
		var length = 0.0;
		length += d.push(1.5);
		var index = 0.0;
		index += d.indexOf(3.5);
		var last = 0.0;
		last += d.lastIndexOf(3.5);
		Sys.println("push " + length + ", indexOf " + index + ", lastIndexOf " + last);
	}
}
