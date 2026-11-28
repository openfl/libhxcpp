// Host code that calls function values, compiled into the host for the script to
// pass its closures to. Haxe 4 makes each function value a Dynamic, and calls it
// with every argument as its own C++ type: an int, a double, a bool, a String...
class HostCalls {
	public static function kind(value:Dynamic):String {
		return if (value == null) "null" else if (Std.isOfType(value, Bool)) "Bool" else if (Std.isOfType(value, Int)) "Int" else
			if (Std.isOfType(value, Float)) "Float" else if (Std.isOfType(value, String)) "String" else "other";
	}

	static function show(label:String, value:Dynamic) {
		Sys.println('$label $value ${kind(value)}');
	}

	public static function ints(label:String, f:Int->Int) {
		var out = [];
		for (i in [0, 255, 256, 70000, -1, -2, -70000, 0x7fffffff, 0x80000000])
			out.push(f(i));
		Sys.println('$label ${out.join(" ")}');
	}

	public static function floats(f:Float->Float) {
		var out = [];
		for (x in [0.0, 1.5, 3.0, -2.0, 255.0, 256.0, 1e300, -1e-300])
			out.push(f(x));
		Sys.println('floats ${out.join(" ")}');
		var negZero = -0.0;
		var nan = Math.NaN;
		var whole = 7;
		Sys.println('floats 1/f(-0.0) ${1 / f(negZero)}, NaN ${Math.isNaN(f(nan))}, from an Int ${f(whole)}');
	}

	public static function bools(f:Bool->Bool) {
		var b = true;
		Sys.println('bools ${f(true)} ${f(false)} ${f(b) ? "if true" : "if false"}');
	}

	public static function dynamics(f:Dynamic->String) {
		var small = 5, big = 300, whole = 2.0, frac = 1.5, negZero = -0.0, b = true;
		Sys.println('dynamics ${f(small)}, ${f(big)}, ${f(whole)}, ${f(frac)}, ${f(negZero)}, ${f(b)}, ${f(false)}, ${f("s")}, ${f(null)}');
	}

	public static function nullables(f:Null<Int>->String) {
		var i = 4;
		Sys.println('nullables ${f(i)} ${f(null)}');
	}

	public static function strings(f:Int->String->String) {
		var s:String = null;
		Sys.println('strings ${f(1, "a")} ${f(2, s)}');
	}

	public static function defaults(f:Int->?Int->String) {
		Sys.println('defaults ${f(3)} ${f(3, 4)}');
	}

	public static function mixed(f:Int->Float->Bool->String->Dynamic->String) {
		var arr = [1, 2];
		Sys.println('mixed ${f(1, 2.5, true, "s", arr)} ${f(-1, -0.0, false, null, null)} ${f(300, 4.0, true, "t", 9)}');
	}

	public static function five(f:Int->Float->Int->Bool->Int->Float) {
		Sys.println('five ${f(1, 0.5, 3, true, 5)}');
	}

	public static function six(f:Int->Int->Int->Int->Int->Int->Int) {
		Sys.println('six ${f(1, 2, 3, 4, 5, 600)}');
	}

	public static function float32(f:Int->Float->String) {
		var v:cpp.Float32 = 1.25;
		Sys.println('float32 ${f(1, v)}');
	}

	public static function arrays(f:Int->Array<Int>->Int) {
		Sys.println('arrays ${f(10, [1, 2, 3])}');
	}

	// No Int, Float or Bool: the boxed call, as before
	public static function objects(f:Array<Int>->String->Int) {
		Sys.println('objects ${f([4, 5], "xyz")}');
	}

	public static function voids(f:Int->Void) {
		f(1);
		f(1000);
	}

	public static function results(fb:Int->Bool, ff:Int->Float, fs:Int->String, fd:Int->Dynamic) {
		var b:Bool = fb(5);
		var x:Float = ff(3);
		var s:String = fs(2);
		Sys.println('results as types $b $x $s');
		show("results Bool", fb(1));
		show("results Float", ff(2));
		show("results whole Float", ff(4));
		show("results String", fs(7));
		show("results Dynamic", fd(2));
		show("results Dynamic", fd(3));
	}

	// Each closure called with an argument of each type, whatever it takes
	public static function anyTypes(label:String, f:Dynamic) {
		Sys.println('$label ${f(5)} ${f(70000)} ${f(2.7)} ${f(-0.0)} ${f(true)}');
	}

	public static function extraArguments(f:Dynamic) {
		Sys.println('extra arguments ${f(1, 2)} ${f(3, 4.5, true)}');
	}

	public static function throws(f:Int->Int) {
		try {
			f(1);
			Sys.println("throws nothing");
		} catch (e:Dynamic) {
			Sys.println('throws caught $e');
		}
	}

	public static function nullFunction() {
		var f:Int->Int = null;
		try {
			f(1);
			Sys.println("null function called");
		} catch (e:Dynamic) {
			Sys.println('null function caught $e');
		}
	}

	public static function twice(f:Int->Int, x:Int):Int {
		return f(f(x));
	}

	// Many calls whose arguments are boxed objects too, with collections between
	public static function many(f:Int->String->Dynamic->Int) {
		var sum = 0;
		for (i in 0...20000) {
			sum += f(i, "v" + i, i * 3);
			if (i % 5000 == 0)
				cpp.vm.Gc.run(true);
		}
		Sys.println('many $sum');
	}

	// Every C++ type a number reaches a call as, alone and beside an Int
	public static function numberTypes(toInt:Int->String, toFloat:Float->String, toDynamic:Dynamic->String) {
		var f32:cpp.Float32 = 1.25;
		var u8:cpp.UInt8 = 200;
		var i8:cpp.Int8 = -100;
		var i16:cpp.Int16 = -30000;
		var u16:cpp.UInt16 = 60000;
		var u32:cpp.UInt32 = 0xB2D05E00;
		var i64:cpp.Int64 = 5;
		var c:cpp.Char = 65;
		Sys.println('number types to Int ${toInt(u8)} ${toInt(i8)} ${toInt(i16)} ${toInt(u16)} ${toInt(c)}');
		Sys.println('number types to Float ${toFloat(f32)}');
		Sys.println('number types to Dynamic ${toDynamic(f32)}, ${toDynamic(u8)}, ${toDynamic(i8)}, ${toDynamic(u16)}, ${toDynamic(u32)}, ${toDynamic(i64)}, ${toDynamic(c)}');
	}

	public static function numberPairs(f:Int->Dynamic->String) {
		var f32:cpp.Float32 = -0.5;
		var u8:cpp.UInt8 = 255;
		var i64:cpp.Int64 = 7;
		Sys.println('number pairs ${f(1, f32)} ${f(2, u8)} ${f(3, i64)}');
	}

	// Calls through a field of an anonymous structure, and of a Dynamic, which
	// generated code reads as a Variant
	public static function fieldCalls(o:{cb:Int->Int, both:Int->Float->String}, d:Dynamic) {
		Sys.println('field calls ${o.cb(5)} ${o.both(2, 0.5)} ${d.cb(6)} ${d.both(3, -0.0)} ${d.cb(true)} ${d.both("x", 1)}');
	}

	// A String alone goes as it is too
	public static function stringsAlone(f:String->String, fd:Dynamic->String) {
		var none:String = null;
		Sys.println('strings alone ${f("a")} ${f(none)} ${fd("b")} ${fd(none)}');
	}

	// hx::callFunction as code that knows the result's type would call it, the
	// way generated code could, with results of every kind wanted from closures
	// of each return type
	public static function typedResults(fi:Int->Int, ff:Float->Float, fb:Bool->Bool, fs:String->String, fd:Int->Dynamic, f0:Void->Int,
			fv:Int->Void, nine:Int->Int->Int->Int->Int->Int->Int->Int->Int->Int, seven:Int->Float->Bool->String->Int->Float->Int->String) {
		var i:Int = untyped __cpp__("::hx::callFunction<int>({0}, 7)", fi);
		var x:Float = untyped __cpp__("::hx::callFunction<double>({0}, 1.5)", ff);
		var b:Bool = untyped __cpp__("::hx::callFunction<bool>({0}, true)", fb);
		var s:String = untyped __cpp__("::hx::callFunction< ::String>({0}, {1})", fs, "q");
		Sys.println('typed results $i $x $b $s');
		var asFloat:Float = untyped __cpp__("::hx::callFunction<double>({0}, 7)", fi);
		var asBool:Bool = untyped __cpp__("::hx::callFunction<bool>({0}, 0)", fi);
		var asString:String = untyped __cpp__("::hx::callFunction< ::String>({0}, 7)", fi);
		var asDynamic:Dynamic = untyped __cpp__("::hx::callFunction< ::Dynamic>({0}, 7)", fi);
		Sys.println('typed results of an Int $asFloat $asBool $asString ${describe(asDynamic)}');
		var floatAsInt:Int = untyped __cpp__("::hx::callFunction<int>({0}, 4.75)", ff);
		var floatAsBool:Bool = untyped __cpp__("::hx::callFunction<bool>({0}, 0.25)", ff);
		var floatAsString:String = untyped __cpp__("::hx::callFunction< ::String>({0}, -0.0)", ff);
		var wholeAsDynamic:Dynamic = untyped __cpp__("::hx::callFunction< ::Dynamic>({0}, 2.0)", ff);
		Sys.println('typed results of a Float $floatAsInt $floatAsBool $floatAsString ${describe(wholeAsDynamic)}');
		var boolAsInt:Int = untyped __cpp__("::hx::callFunction<int>({0}, false)", fb);
		var intToBool:Int = untyped __cpp__("::hx::callFunction<int>({0}, 5)", fb);
		var intToBoolAsBool:Bool = untyped __cpp__("::hx::callFunction<bool>({0}, 5)", fb);
		var boolAsDynamic:Dynamic = untyped __cpp__("::hx::callFunction< ::Dynamic>({0}, false)", fb);
		Sys.println('typed results of a Bool $boolAsInt $intToBool $intToBoolAsBool ${describe(boolAsDynamic)}');
		var none:String = null;
		var stringAsDynamic:Dynamic = untyped __cpp__("::hx::callFunction< ::Dynamic>({0}, {1})", fs, none);
		var stringAsInt:Int = untyped __cpp__("::hx::callFunction<int>({0}, {1})", fs, "r");
		Sys.println('typed results of a String ${describe(stringAsDynamic)} $stringAsInt');
		var dynAsInt:Int = untyped __cpp__("::hx::callFunction<int>({0}, 3)", fd);
		var dynAsFloat:Float = untyped __cpp__("::hx::callFunction<double>({0}, 3)", fd);
		var dynAsString:String = untyped __cpp__("::hx::callFunction< ::String>({0}, 3)", fd);
		Sys.println('typed results of a Dynamic $dynAsInt $dynAsFloat $dynAsString');
		var noArgs:Int = untyped __cpp__("::hx::callFunction<int>({0})", f0);
		untyped __cpp__("::hx::callFunction<void>({0}, 40)", fv);
		untyped __cpp__("::hx::callFunction<void>({0}, 2)", fv);
		var nineArgs:Int = untyped __cpp__("::hx::callFunction<int>({0}, 1, 2, 3, 4, 5, 6, 7, 8, 9)", nine);
		var sevenArgs:String = untyped __cpp__("::hx::callFunction< ::String>({0}, 1, 2.5, true, {1}, 5, -0.0, 7)", seven, "s");
		Sys.println('typed results with $noArgs and $nineArgs and $sevenArgs arguments');
		var nullFunction:Int->Int = null;
		try {
			var never:Int = untyped __cpp__("::hx::callFunction<int>({0}, 1)", nullFunction);
			Sys.println('typed results of a null function $never');
		} catch (e:Dynamic) {
			Sys.println('typed results of a null function caught $e');
		}
	}

	static function describe(d:Dynamic):String {
		return '$d ${kind(d)}';
	}
}
