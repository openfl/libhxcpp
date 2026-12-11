class ScriptThing extends HostSide.HostBase {
	override public function act():Void {
		Script.first();
	}
}

class Script {
	static function second():Void {
		throw "script";
	}

	public static function first():Void {
		second();
	}

	static function firstInt(n:Int):Int {
		first();
		return n;
	}

	static function nullUse():Void {
		var a:Array<Int> = null;
		a.push(1);
	}

	static function viaNull():Void {
		nullUse();
	}

	static function viaHost():Void {
		HostSide.fail();
	}

	static function again():Void {
		try {
			first();
		} catch (e:Dynamic) {
			throw e;
		}
	}

	static function viaText():Void {
		HostSide.failText(1);
	}

	static function viaTextNamed():Void {
		HostSide.failTextNamed("named");
	}

	static function decoy():Void {
		throw "decoy";
	}

	// An exception thrown and caught before each case: its call must be on no
	// stack printed after it
	static function before():Void {
		try {
			decoy();
		} catch (e:Dynamic) {}
	}

	public static function main() {
		before();
		HostSide.run("thrown two calls down", function() first());
		before();
		HostSide.runInt("thrown under a function that takes an Int", function(n) return firstInt(n));
		before();
		HostSide.run("a null object used", function() viaNull());
		before();
		HostSide.runAct("thrown under a method the script overrides", new ScriptThing());
		before();
		HostSide.run("thrown by host code the script called", function() viaHost());
		before();
		HostSide.run("caught by the script and thrown again", function() again());
		if (HostSide.jit) {
			before();
			HostSide.run("not Haxe's, through a typed entry", function() viaText());
			before();
			HostSide.run("not Haxe's, through a stub", function() viaTextNamed());
		}
		before();
		first();
	}
}
