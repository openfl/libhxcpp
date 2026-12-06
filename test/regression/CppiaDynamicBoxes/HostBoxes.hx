// Host code that holds the results of a script's callbacks as Dynamic values,
// compiled into the host for the script to pass its closures to
class HostBoxes {
	public static function describe(d:Dynamic):String
		return '${Type.typeof(d)} ${Std.isOfType(d, Int)} ${Std.isOfType(d, Float)} $d';

	public static function ints(values:Array<Int>, f:Int->Int):String {
		var out = [];
		for (v in values) {
			var d:Dynamic = f(v);
			out.push(describe(d));
		}
		return out.join(", ");
	}

	public static function floats(values:Array<Float>, f:Float->Float):String {
		var out = [];
		for (v in values) {
			var d:Dynamic = f(v);
			out.push(describe(d));
		}
		return out.join(", ");
	}

	// Many results added up, through the boxes the host holds them in
	public static function sum(count:Int, f:Int->Int):Float {
		var total = 0.0;
		for (i in 0...count)
			total += f(i);
		return total;
	}
}
