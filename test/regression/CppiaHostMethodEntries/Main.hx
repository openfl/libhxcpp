// Jitted script code calls a host instance method through a typed entry that
// takes the object and the arguments in registers, where the method takes up to
// three Ints, Bools, Floats or objects and gives one of those or nothing: the
// entry calling the host class's own method where the object is of that class
// and no script class overrides it, and the virtual one otherwise. Anything
// else takes the method's script stub as before. Every kind of argument and
// result, methods an entry does not take, host overrides, script overrides,
// super calls, host code calling back into the script, a throw and a null
// object, through the host class's type and through script classes' types.
// The same calls run compiled into the host, then as a script with the JIT off
// and on, and print the same lines each time.
function main() {
	Sys.println("-- compiled");
	Compiled.run();
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [false, true]) {
		Sys.println(jit ? "-- script, JIT on" : "-- script, JIT off");
		cpp.cppia.Host.enableJit(jit);
		try {
			cpp.cppia.Host.runFile(script);
		} catch (e:Dynamic) {
			Sys.println("error: " + e);
		}
	}
}

// The same calls as Script.hx, compiled into the host
class CompiledScriptCalc extends HostCalc {
	public function new() {
		super();
	}

	// Host methods called on this, without naming it
	public function own():String
		return ([getInt(), getFloat(), half(3), getBool(), getSelf() == this, mix(1, 0.5, true)] : Array<Dynamic>).join(" ");
}

class CompiledOverCalc extends HostCalc {
	public function new() {
		super();
	}

	override public function addInt(a:Int):Int
		return a + 50;

	override function get_prop():Float
		return 99.0;
}

class CompiledSuperCalc extends HostCalc {
	public function new() {
		super();
	}

	override public function half(x:Float):Float
		return super.half(x) + 1;

	override public function getInt():Int
		return super.getInt() * 10;
}

class Compiled {
	// Every method through the host class's type, which reaches any override
	static function all(c:HostCalc):String {
		var out:Array<Dynamic> = [];
		c.none();
		out.push(c.getInt());
		out.push(c.getBool());
		out.push(c.getFloat());
		out.push(c.getSelf() == c);
		out.push(c.getDynamic());
		out.push(c.addInt(5));
		out.push(c.flip(true));
		out.push(c.half(9));
		out.push(c.mix(3, 0.25, true));
		out.push(c.mix(3, 0.25, false));
		out.push(c.three(1, 2, 3));
		out.push(c.four(1, 2, 3, 4));
		out.push(c.measure("abc"));
		out.push(c.measure(null));
		out.push(c.sumArray([1, 2, 3]));
		out.push(c.sumArray(null));
		c.setValue(1.5);
		out.push(c.valueOf(c));
		out.push(c.valueOf(null));
		out.push(c.orDefault(4));
		out.push(c.orDefault(null));
		out.push(c.single(1.25));
		out.push(c.callBack(x -> x * x));
		c.prop = 3;
		out.push(c.prop);
		out.push(c.value);
		return out.join(" ");
	}

	// Some of the same calls through a script class's own type
	static function viaScript(c:CompiledScriptCalc):String {
		c.none();
		c.prop = 2;
		return [c.getInt(), c.addInt(5), c.half(9), c.mix(3, 0.25, true), c.three(1, 2, 3), c.prop, c.valueOf(c)].join(" ");
	}

	static function viaOver(c:CompiledOverCalc):String {
		c.prop = 2;
		return [c.getInt(), c.addInt(5), c.half(9), c.prop, c.value].join(" ");
	}

	static function viaSuper(c:CompiledSuperCalc):String {
		return [c.getInt(), c.addInt(5), c.half(9)].join(" ");
	}

	// The host's static functions
	static function statics():String {
		// The host's state carries over from one run to the next
		HostCalc.count = 0;
		var c = new HostCalc();
		c.setValue(0.25);
		HostCalc.sCount();
		var out:Array<Dynamic> = [HostCalc.sInt(4), HostCalc.sMix(3, 0.5, false, c), HostCalc.sMix(3, 0.5, true, null),
			HostCalc.sFive(1, 2, 3, 4, 5), HostCalc.sText("four"), HostCalc.sSelf(c) == c, HostCalc.sSelf(null) == null];
		var t = 0;
		for (i in 0...20000)
			t += HostCalc.sInt(i & 63);
		out.push(t);
		for (k in 0...2)
			try {
				out.push(HostCalc.sFail(k));
			} catch (e:String) {
				out.push(e);
			}
		return out.join(" ");
	}

	public static function run() {
		Sys.println('statics ${statics()}');
		var receivers:Array<HostCalc> = [new HostCalc(), new HostCalcChild(), new CompiledScriptCalc(), new CompiledOverCalc(), new CompiledSuperCalc()];
		for (c in receivers)
			Sys.println('all ${all(c)}');
		Sys.println('script type ${viaScript(new CompiledScriptCalc())}');
		Sys.println('own ${new CompiledScriptCalc().own()}');
		Sys.println('override type ${viaOver(new CompiledOverCalc())}');
		Sys.println('super type ${viaSuper(new CompiledSuperCalc())}');

		// Enough calls that each loop runs jitted
		var c = new CompiledScriptCalc();
		var plain = new HostCalc();
		var t = 0.0;
		for (i in 0...20000) {
			c.prop = c.prop / 4 + 1;
			t += c.half(i) + c.addInt(i) + plain.mix(i, 0.5, i % 2 == 0);
			c.setValue(c.prop / 2);
		}
		Sys.println('loop $t ${c.value}');

		var caught = [];
		for (k in 0...4)
			try {
				caught.push(Std.string(c.fail(k)));
			} catch (e:String) {
				caught.push(e);
			}
		Sys.println('throws $caught');

		var nullHost:HostCalc = null;
		try {
			nullHost.getInt();
			Sys.println('null host passes');
		} catch (e:Dynamic) {
			Sys.println('null host throws');
		}
		var nullScript:CompiledScriptCalc = null;
		try {
			nullScript.addInt(1);
			Sys.println('null script passes');
		} catch (e:Dynamic) {
			Sys.println('null script throws');
		}
	}
}
