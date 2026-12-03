// Host functions with their arguments in registers when the script calls them
class HostMath {
	public var calls = 0;

	public function new() {}

	public function mix(a:Int, b:Float, c:Int):Float {
		calls++;
		return a * 2 + b * 0.5 - c;
	}

	public function three(a:Int, b:Int, c:Int):Int {
		calls++;
		if (a == 13)
			throw 'three $a $b $c';
		return a * 100 + b * 10 + c;
	}

	public function floats(a:Float, b:Float, c:Float):Float {
		calls++;
		return a - b * 0.5 + c * 0.25;
	}

	public static function four(a:Int, b:Int, c:Int, d:Int):Int {
		return ((a * 31 + b) * 31 + c) * 31 + d;
	}

	public static function five(a:Int, b:Float, c:Int, d:Float, e:Int):Float {
		return a + b * 2 + c * 3 + d * 4 + e * 5;
	}
}
