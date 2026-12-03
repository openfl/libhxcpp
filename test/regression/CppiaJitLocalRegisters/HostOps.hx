// Host functions the script calls, one throwing a String and one an Int
class HostOps {
	public static function check(x:Int):Int {
		if (x % 5 == 4)
			throw 'host $x';
		return x + 1;
	}

	public static function throwInt(x:Int):Void {
		throw x;
	}

	public static function scale(x:Float, k:Int):Float {
		return x * 0.5 + k;
	}
}
