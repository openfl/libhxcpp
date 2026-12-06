// Host code that calls a script's function values: through libhxcpp's typed
// helpers, ::hx::callScript_<arguments><result>, as hxc writes such calls, and
// through Dynamic, as any host code calling a function value does. The script
// sees the host's class through an extern, so its calls go to the host's
#if cppia
extern class HostCalls {
	public static function i(f:Void->Int):Int;
	public static function f(f:Void->Float):Float;
	public static function b(f:Void->Bool):Bool;
	public static function v(f:Void->Void):Void;
	public static function ii(f:Int->Int, a:Int):Int;
	public static function ff(f:Float->Float, a:Float):Float;
	public static function bb(f:Bool->Bool, a:Bool):Bool;
	public static function ib(f:Int->Bool, a:Int):Bool;
	public static function iv(f:Int->Void, a:Int):Void;
	public static function ifbif(f:(Int, Float, Bool, Int) -> Float, a:Int, x:Float, c:Bool, d:Int):Float;
	public static function repeat(f:Int->Int, count:Int):Int;
	public static function str(f:String->String, s:String):String;
	public static function arr(f:Array<Int>->Array<Int>, a:Array<Int>):Array<Int>;
	public static function boxedInt(f:Int->Int, x:Int):Dynamic;
	public static function boxedFloat(f:Int->Float, x:Int):Dynamic;
	public static function catchII(f:Int->Int, x:Int):String;
	public static function gc():Void;
}
#else
@:keep
class HostCalls {
	public static function i(f:Void->Int):Int
		return untyped __cpp__("::hx::callScript_i({0})", f);

	public static function f(f:Void->Float):Float
		return untyped __cpp__("::hx::callScript_f({0})", f);

	public static function b(f:Void->Bool):Bool
		return untyped __cpp__("::hx::callScript_b({0})", f);

	public static function v(f:Void->Void):Void
		untyped __cpp__("::hx::callScript_v({0})", f);

	public static function ii(f:Int->Int, a:Int):Int
		return untyped __cpp__("::hx::callScript_ii({0},{1})", f, a);

	public static function ff(f:Float->Float, a:Float):Float
		return untyped __cpp__("::hx::callScript_ff({0},{1})", f, a);

	public static function bb(f:Bool->Bool, a:Bool):Bool
		return untyped __cpp__("::hx::callScript_bb({0},{1})", f, a);

	public static function ib(f:Int->Bool, a:Int):Bool
		return untyped __cpp__("::hx::callScript_ib({0},{1})", f, a);

	public static function iv(f:Int->Void, a:Int):Void
		untyped __cpp__("::hx::callScript_iv({0},{1})", f, a);

	public static function ifbif(f:(Int, Float, Bool, Int) -> Float, a:Int, x:Float, c:Bool, d:Int):Float
		return untyped __cpp__("::hx::callScript_ifbif({0},{1},{2},{3},{4})", f, a, x, c, d);

	// The sum of count calls, as a host's event loop calls one function
	public static function repeat(f:Int->Int, count:Int):Int {
		var sum = 0;
		for (i in 0...count)
			sum += untyped __cpp__("::hx::callScript_ii({0},{1})", f, i);
		return sum;
	}

	// Calls through Dynamic, with the arguments and the result as objects
	public static function str(f:String->String, s:String):String
		return f(s);

	public static function arr(f:Array<Int>->Array<Int>, a:Array<Int>):Array<Int>
		return f(a);

	public static function boxedInt(f:Int->Int, x:Int):Dynamic {
		var d:Dynamic = f(x);
		return d;
	}

	public static function boxedFloat(f:Int->Float, x:Int):Dynamic {
		var d:Dynamic = f(x);
		return d;
	}

	// A throw from the function, caught here
	public static function catchII(f:Int->Int, x:Int):String {
		return try {
			Std.string(ii(f, x));
		} catch (e:Dynamic) {
			"caught " + e;
		}
	}

	public static function gc():Void
		cpp.vm.Gc.run(true);
}
#end
