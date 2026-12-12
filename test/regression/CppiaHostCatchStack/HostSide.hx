import haxe.CallStack;

// What the script calls: each function runs something of the script's inside
// a try and, for what it throws, prints the script's calls on the exception's
// stack
class HostSide {
	public static var jit:Bool = false;

	// A call with no argument, which boxes nothing
	public static function run(name:String, fn:Void->Void):Void {
		try {
			fn();
			Sys.println(name + ": threw nothing");
		} catch (e:Dynamic) {
			show(name, e);
		}
	}

	// A call with an Int, which a script function takes as it is
	public static function runInt(name:String, fn:Int->Int):Void {
		try {
			Sys.println(name + ": threw nothing, gave " + fn(3));
		} catch (e:Dynamic) {
			show(name, e);
		}
	}

	// A method the script overrides
	public static function runAct(name:String, thing:HostBase):Void {
		try {
			thing.act();
			Sys.println(name + ": threw nothing");
		} catch (e:Dynamic) {
			show(name, e);
		}
	}

	public static function fail():Void {
		throw "host";
	}

	// A C++ exception that is not Haxe's. No Haxe catch takes one, so interpreted
	// it would end the process; a call from compiled script code catches it and
	// hands its text on. The Int makes the call one through a typed entry, and
	// the String one through the function's stub
	public static function failText(n:Int):Void {
		untyped __cpp__('throw "host text"');
	}

	public static function failTextNamed(s:String):Void {
		untyped __cpp__('throw "host text"');
	}

	public static function show(name:String, e:Dynamic):Void {
		var calls = [];
		for (item in CallStack.exceptionStack()) {
			var call = switch item {
				case FilePos(Method(c, m), _, _) | Method(c, m): c + "." + m;
				default: null;
			}
			if (call != null && (StringTools.startsWith(call, "Script") || StringTools.startsWith(call, "HostSide.fail")))
				calls.push(call);
		}
		Sys.println(name + ": " + e + " from " + (calls.length == 0 ? "no call of the script" : calls.join(" < ")));
	}
}

class HostBase {
	public function new() {}

	public function act():Void {}
}
