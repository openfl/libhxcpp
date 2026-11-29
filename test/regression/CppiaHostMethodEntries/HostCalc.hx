// Host classes the script calls methods of, compiled into the host. Their methods
// take and give every kind a typed entry takes, and some it does not
class HostCalc {
	public var value:Float = 0;
	public var calls = 0;

	public static var count = 0;

	public function new() {}

	// Static functions, whose entries take no object and up to four arguments
	public static function sCount():Void
		count++;

	public static function sInt(a:Int):Int
		return a * 3 + count;

	public static function sMix(a:Int, x:Float, b:Bool, o:HostCalc):Float
		return (b ? a : -a) + x + (o == null ? 0.5 : o.value);

	public static function sFive(a:Int, b:Int, c:Int, d:Int, e:Int):Int
		return a + b + c + d + e * 10;

	public static function sText(s:String):Int
		return s.length;

	public static function sSelf(c:HostCalc):HostCalc
		return c;

	public static function sFail(k:Int):Int {
		if (k > 0)
			throw 'static fail $k';
		return k;
	}

	public function none():Void
		calls++;

	public function getInt():Int
		return 7 + calls;

	public function getBool():Bool
		return calls % 2 == 0;

	public function getFloat():Float
		return 2.5 + calls;

	public function getSelf():HostCalc
		return this;

	public function getDynamic():Dynamic
		return calls > 0 ? (calls : Dynamic) : null;

	public function addInt(a:Int):Int
		return a + 1;

	public function flip(b:Bool):Bool
		return !b;

	public function half(x:Float):Float
		return x / 2;

	public function mix(a:Int, x:Float, b:Bool):Float
		return b ? a + x : a - x;

	public function three(a:Int, b:Int, c:Int):Int
		return a * 100 + b * 10 + c;

	// Four arguments, and a String, which an entry does not take
	public function four(a:Int, b:Int, c:Int, d:Int):Int
		return a + b * 2 + c * 3 + d * 4;

	public function measure(s:String):Int
		return s == null ? -1 : s.length;

	public function sumArray(a:Array<Int>):Int {
		var t = 0;
		if (a != null)
			for (v in a)
				t += v;
		return t;
	}

	public function valueOf(o:HostCalc):Float
		return o == null ? -1 : o.value;

	public function orDefault(n:Null<Int>):Int
		return n == null ? -1 : n;

	public function single(f:cpp.Float32):cpp.Float32
		return f * 2;

	public function fail(k:Int):Int {
		if (k > 1)
			throw 'fail $k';
		return k;
	}

	public function callBack(f:Int->Int):Int
		return f(3) + f(4);

	public function setValue(v:Float):Void
		value = v;

	public var prop(get, set):Float;

	function get_prop():Float
		return value;

	function set_prop(v:Float):Float
		return value = v * 2;
}
