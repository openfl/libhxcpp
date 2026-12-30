class Part {
	public var size:Float = 1.5;
	public var next:Part;

	public function new() {}
}

/** A local whose new value is worked out from an assignment to it, and comes to what it held before **/
class Script {
	static function floats() {
		var x = 1.0;
		x = (x += 1) - 1;
		Sys.println("back to the same: " + x);
		var seed = 5.0;
		seed = (seed = seed * 31) % 10;
		Sys.println("remainder: " + seed);
		var v = -1.5;
		v = -(new Part().size += (v -= v));
		Sys.println("through a field: " + v);
		x = 3;
		x = Math.max(x /= 3, 3);
		Sys.println("through a call: " + x);
		x = 2;
		x *= (x = 1);
		Sys.println("times: " + x);
		x = 4;
		x += (x = 0);
		Sys.println("plus nothing: " + x);
	}

	static function objects() {
		var a = new Part(), b = new Part(), at = a;
		b.next = a;
		b.size = 2;
		at = (at = b).next;
		Sys.println("object: " + (at == a) + " " + at.size);
		var one = "one", s = one;
		s = (s = "two") == "two" ? one : s;
		Sys.println("String: " + s);
		var list:Array<Dynamic> = [1, "a"], d:Dynamic = list;
		d = (d = 5) == 5 ? list : null;
		Sys.println("Dynamic: " + d);
	}

	/** What the value did to the local stays where the assignment does not happen **/
	static function leftOut() {
		var x = 1.0;
		try {
			x = {
				x = 5;
				if (x > 2)
					throw "out";
				7;
			}
		} catch (e:String) {
			Sys.println("thrown: " + x);
		}
		var i = 0;
		while (i++ < 3)
			x = {
				x = i * 10.0;
				if (i == 2)
					break;
				7;
			}
		Sys.println("break: " + x);
		var s = "a";
		for (n in 0...3)
			s = {
				s += n;
				if (n == 1)
					continue;
				s + "-";
			}
		Sys.println("continue: " + s);
	}

	static function main() {
		floats();
		objects();
		leftOut();
	}
}
