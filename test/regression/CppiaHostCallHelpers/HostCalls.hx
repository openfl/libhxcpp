// Host code that calls function values through libhxcpp's typed helpers, as hxc
// writes such calls in a build that uses libhxcpp:
// ::hx::callScript_<arguments><result>, i Int, f Float, b Bool, v no result.
// The script sees the host's class through an extern, so it has no copy of its
// own and its calls go to the host's
#if cppia
extern class HostCalls {
	public static function i(f:Void->Int):Int;
	public static function f(f:Void->Float):Float;
	public static function b(f:Void->Bool):Bool;
	public static function v(f:Void->Void):Void;
	public static function ii(f:Int->Int, a:Int):Int;
	public static function fi(f:Float->Int, a:Float):Int;
	public static function bi(f:Bool->Int, a:Bool):Int;
	public static function if_(f:Int->Float, a:Int):Float;
	public static function ff(f:Float->Float, a:Float):Float;
	public static function bf(f:Bool->Float, a:Bool):Float;
	public static function ib(f:Int->Bool, a:Int):Bool;
	public static function fb(f:Float->Bool, a:Float):Bool;
	public static function bb(f:Bool->Bool, a:Bool):Bool;
	public static function iv(f:Int->Void, a:Int):Void;
	public static function fv(f:Float->Void, a:Float):Void;
	public static function bv(f:Bool->Void, a:Bool):Void;
	public static function iff(f:(Int, Float) -> Float, a:Int, x:Float):Float;
	public static function fbi(f:(Float, Bool) -> Int, x:Float, c:Bool):Int;
	public static function bib(f:(Bool, Int) -> Bool, c:Bool, a:Int):Bool;
	public static function ifbi(f:(Int, Float, Bool) -> Int, a:Int, x:Float, c:Bool):Int;
	public static function bfiv(f:(Bool, Float, Int) -> Void, c:Bool, x:Float, a:Int):Void;
	public static function ifbif(f:(Int, Float, Bool, Int) -> Float, a:Int, x:Float, c:Bool, d:Int):Float;
	public static function ffffb(f:(Float, Float, Float, Float) -> Bool, a:Float, b:Float, c:Float, d:Float):Bool;
	public static function repeat(f:Int->Int, count:Int):Int;
	public static function callNull():String;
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

	public static function fi(f:Float->Int, a:Float):Int
		return untyped __cpp__("::hx::callScript_fi({0},{1})", f, a);

	public static function bi(f:Bool->Int, a:Bool):Int
		return untyped __cpp__("::hx::callScript_bi({0},{1})", f, a);

	public static function if_(f:Int->Float, a:Int):Float
		return untyped __cpp__("::hx::callScript_if({0},{1})", f, a);

	public static function ff(f:Float->Float, a:Float):Float
		return untyped __cpp__("::hx::callScript_ff({0},{1})", f, a);

	public static function bf(f:Bool->Float, a:Bool):Float
		return untyped __cpp__("::hx::callScript_bf({0},{1})", f, a);

	public static function ib(f:Int->Bool, a:Int):Bool
		return untyped __cpp__("::hx::callScript_ib({0},{1})", f, a);

	public static function fb(f:Float->Bool, a:Float):Bool
		return untyped __cpp__("::hx::callScript_fb({0},{1})", f, a);

	public static function bb(f:Bool->Bool, a:Bool):Bool
		return untyped __cpp__("::hx::callScript_bb({0},{1})", f, a);

	public static function iv(f:Int->Void, a:Int):Void
		untyped __cpp__("::hx::callScript_iv({0},{1})", f, a);

	public static function fv(f:Float->Void, a:Float):Void
		untyped __cpp__("::hx::callScript_fv({0},{1})", f, a);

	public static function bv(f:Bool->Void, a:Bool):Void
		untyped __cpp__("::hx::callScript_bv({0},{1})", f, a);

	public static function iff(f:(Int, Float) -> Float, a:Int, x:Float):Float
		return untyped __cpp__("::hx::callScript_iff({0},{1},{2})", f, a, x);

	public static function fbi(f:(Float, Bool) -> Int, x:Float, c:Bool):Int
		return untyped __cpp__("::hx::callScript_fbi({0},{1},{2})", f, x, c);

	public static function bib(f:(Bool, Int) -> Bool, c:Bool, a:Int):Bool
		return untyped __cpp__("::hx::callScript_bib({0},{1},{2})", f, c, a);

	public static function ifbi(f:(Int, Float, Bool) -> Int, a:Int, x:Float, c:Bool):Int
		return untyped __cpp__("::hx::callScript_ifbi({0},{1},{2},{3})", f, a, x, c);

	public static function bfiv(f:(Bool, Float, Int) -> Void, c:Bool, x:Float, a:Int):Void
		untyped __cpp__("::hx::callScript_bfiv({0},{1},{2},{3})", f, c, x, a);

	public static function ifbif(f:(Int, Float, Bool, Int) -> Float, a:Int, x:Float, c:Bool, d:Int):Float
		return untyped __cpp__("::hx::callScript_ifbif({0},{1},{2},{3},{4})", f, a, x, c, d);

	public static function ffffb(f:(Float, Float, Float, Float) -> Bool, a:Float, b:Float, c:Float, d:Float):Bool
		return untyped __cpp__("::hx::callScript_ffffb({0},{1},{2},{3},{4})", f, a, b, c, d);

	// The sum of count calls, as a host's event loop or sort calls one function
	public static function repeat(f:Int->Int, count:Int):Int {
		var sum = 0;
		for (i in 0...count)
			sum += untyped __cpp__("::hx::callScript_ii({0},{1})", f, i);
		return sum;
	}

	// A null function value throws as calling it through Dynamic does
	public static function callNull():String {
		var f:Int->Int = null;
		return try {
			Std.string(ii(f, 1));
		} catch (e:Dynamic) {
			"throws";
		}
	}
}
#end
