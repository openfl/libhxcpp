typedef Holder = {value:String};

class Script {
	static function show(name:String, value:Dynamic) {
		Sys.println(name + " gave " + value);
	}

	// One function in the local, so the call goes straight to its compiled code
	static function knownString() {
		var run = function(b:Bool):String { if (b) throw "boom"; return "fine"; };
		for (bad in [false, true])
			try { show("known String", run(bad)); } catch (e:Dynamic) { Sys.println("known String caught " + e); }
	}

	static function knownStringOnly() {
		var run = function(b:Bool):String { throw "boom"; };
		try { Sys.println(run(true)); } catch (e:Dynamic) { Sys.println("known String that only throws caught " + e); }
	}

	static function knownInt() {
		var run = function(i:Int):Int { if (i > 0) throw "boom"; return i; };
		for (i in [0, 1])
			try { show("known Int", run(i)); } catch (e:Dynamic) { Sys.println("known Int caught " + e); }
	}

	static function knownFloat() {
		var run = function(i:Int):Float { if (i > 0) throw "boom"; return 0.5; };
		for (i in [0, 1])
			try { show("known Float", run(i)); } catch (e:Dynamic) { Sys.println("known Float caught " + e); }
	}

	// Two functions the local may hold, so the call checks the closure it has, and
	//  goes straight to its code once that is compiled, on the second call
	static function anyString(other:Bool) {
		var run = function(b:Bool):String { if (b) throw "boom"; return "fine"; };
		if (other)
			run = function(b:Bool):String { return "other"; };
		for (bad in [false, true, false, true])
			try { show("any String", run(bad)); } catch (e:Dynamic) { Sys.println("any String caught " + e); }
	}

	// A null object used in the function, which HXCPP_CHECK_POINTER throws
	static function nullField() {
		var read = function(h:Holder):String { return h.value; };
		for (h in [{value: "set"}, null])
			try { show("null field", read(h)); } catch (e:Dynamic) { Sys.println("null field caught " + e); }
	}

	// Held in a structure in an array, as a list of handlers is
	static function inStructure() {
		var uses:Array<{name:String, run:Bool->String}> = [{name: "in a structure", run: function(b) { if (b) throw "boom"; return "fine"; }}];
		for (use in uses)
			for (bad in [false, true])
				try { show(use.name, use.run(bad)); } catch (e:Dynamic) { Sys.println(use.name + " caught " + e); }
	}

	static function main() {
		knownString();
		knownStringOnly();
		knownInt();
		knownFloat();
		// Never set, so the local may hold either function as far as the compiler knows
		anyString(Sys.getEnv("CPPIA_HELD_CLOSURE_OTHER") != null);
		nullField();
		inStructure();
	}
}
