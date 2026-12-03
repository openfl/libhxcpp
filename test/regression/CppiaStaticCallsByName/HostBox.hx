// An abstract over a host type: its methods are static functions of a private
// implementation class, for which the host gives a script no binding, so a
// script calls them by name
abstract HostBox(Array<Float>) {
	public var length(get, never):Int;

	public function new(count:Int) {
		this = [for (i in 0...count) i * 0.5];
	}

	function get_length():Int
		return this.length;

	@:arrayAccess public function get(index:Int):Float
		return this[index];

	@:arrayAccess public function set(index:Int, value:Float):Float
		return this[index] = value;

	public function label(prefix:String, upper:Bool):String {
		var s = prefix + this.length;
		return upper ? s.toUpperCase() : s;
	}

	public function sumInts(values:Array<Int>):Int {
		var total = 0;
		for (v in values)
			total += v;
		return total;
	}

	public function pick(value:Dynamic):Dynamic
		return value;

	public function maybe(?n:Null<Int>):Int
		return n == null ? -1 : n;

	public function single(value:cpp.Float32):cpp.Float32
		return value * 2;

	public function isLong():Bool
		return this.length > 3;

	public function clear():Void {
		for (i in 0...this.length)
			this[i] = 0;
	}

	public function six(a:Int, b:Float, c:String, d:Bool, e:Int, f:Float):String
		return '$a $b $c $d $e $f';

	public function twice(value:haxe.Int64):haxe.Int64
		return value * 2;

	public function fail(x:Int):Int {
		if (x > 1)
			throw "too big " + x;
		return x;
	}

	public static function make(count:Int):HostBox
		return new HostBox(count);
}
