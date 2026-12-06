// Host code that calls a function value many times, as a library does
class HostRuns {
	public static function describe(d:Dynamic):String {
		var kind = if (d == null) "null" else if (Std.isOfType(d, Bool)) "Bool" else if (Std.isOfType(d, Int)) "Int" else
			if (Std.isOfType(d, Float)) "Float" else if (Std.isOfType(d, String)) "String" else "other";
		return '$d $kind';
	}

	// Haxe 4 code calling a function value, which gets each result as a Dynamic
	public static function each(label:String, f:Int->Dynamic, values:Array<Int>) {
		var out = [for (v in values) describe(f(v))];
		Sys.println('$label ${out.join(", ")}');
	}

	// Calls as code that knows the result's type makes them
	public static function typed(label:String, fi:Int->Int, ff:Float->Float, fb:Bool->Bool, fs:String->String) {
		var total = 0;
		var x = 0.0;
		var n = 0;
		var s = "";
		for (i in 0...20) {
			var r:Int = untyped __cpp__("::hx::callFunction<int>({0}, {1})", fi, i);
			total += r;
			var y:Float = untyped __cpp__("::hx::callFunction<double>({0}, {1})", ff, i * 0.5);
			x += y;
			var b:Bool = untyped __cpp__("::hx::callFunction<bool>({0}, {1})", fb, i % 3 == 0);
			if (b)
				n++;
			var t:String = untyped __cpp__("::hx::callFunction< ::String>({0}, {1})", fs, s.length > 12 ? "" : s);
			s = t;
		}
		Sys.println('$label $total $x $n $s');
	}

	// One function called with arguments and results of every kind, more kinds
	// of call than a function keeps compiled entries for
	public static function kinds(f:Int->Int) {
		var out = [];
		for (i in 0...3) {
			var a:Int = untyped __cpp__("::hx::callFunction<int>({0}, {1})", f, i);
			var b:Int = untyped __cpp__("::hx::callFunction<int>({0}, {1})", f, i == 1);
			var c:Bool = untyped __cpp__("::hx::callFunction<bool>({0}, {1})", f, i);
			var d:Bool = untyped __cpp__("::hx::callFunction<bool>({0}, {1})", f, i == 2);
			var e:Float = untyped __cpp__("::hx::callFunction<double>({0}, {1})", f, i);
			var g:Float = untyped __cpp__("::hx::callFunction<double>({0}, {1})", f, i != 0);
			var h:String = untyped __cpp__("::hx::callFunction< ::String>({0}, {1})", f, i);
			var k:String = untyped __cpp__("::hx::callFunction< ::String>({0}, {1})", f, i == 0);
			var l:Dynamic = untyped __cpp__("::hx::callFunction< ::Dynamic>({0}, {1})", f, i);
			var m:Dynamic = untyped __cpp__("::hx::callFunction< ::Dynamic>({0}, {1})", f, i == 1);
			untyped __cpp__("::hx::callFunction<void>({0}, {1})", f, i);
			untyped __cpp__("::hx::callFunction<void>({0}, {1})", f, i == 2);
			out.push('$a $b $c $d $e $g $h $k ${describe(l)} ${describe(m)}');
		}
		Sys.println('kinds ${out.join(", ")}');
	}

	// A function value called from here that calls back into here
	public static function call(f:Int->Float, n:Int):Float
		return f(n);

	// Calls with collections between them
	public static function collecting(f:Int->Int):Int {
		var t = 0;
		for (i in 0...300) {
			if (i % 50 == 0)
				cpp.vm.Gc.run(true);
			var r:Int = f(i);
			t = (t * 31 + r) | 0;
		}
		return t;
	}
}
