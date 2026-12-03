// Host code that calls the closures it is given, compiled into the host for the
// script to pass its closures to
class HostRunner {
	public static function sum(count:Int, f:Int->Int):Int {
		var total = 0;
		for (i in 0...count)
			total += f(i);
		return total;
	}

	public static function each(count:Int, f:Int->Void):Void {
		for (i in 0...count)
			f(i);
	}

	public static function texts(count:Int, f:Int->String):String {
		var out = [];
		for (i in 0...count)
			out.push(f(i));
		return out.join(", ");
	}

	public static function floats(f:Float->Float):Float {
		return f(1.5) + f(-2.25);
	}
}
