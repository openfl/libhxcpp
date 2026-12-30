enum Pair {
	Two(a:Int, b:Dynamic);
}

/** A throw where a value is wanted, which Haxe also writes for a field of a null it can see **/
class Script {
	static function show(name:String, f:Void->Dynamic) {
		Sys.println(name + " " + (try Std.string(f()) catch (e:String) "threw " + e catch (e:Dynamic) "threw"));
	}

	static function takes(a:Int, b:Dynamic):Dynamic {
		return b;
	}

	static function main() {
		var one = 1;
		show("switch", () -> switch (throw "a") { case 7: 1; case 0: 2; default: 3; });
		show("switch on a field of null", () -> switch ((null : Dynamic).a) { case 7: 1.5; case 0: 2.5; default: 3.5; });
		show("enum argument", () -> Two(1, throw "b"));
		show("enum argument, a field of null", () -> Two(1, (null : Dynamic).a));
		show("argument", () -> takes(1, throw "c"));
		show("list item", () -> ([1, throw "d"] : Array<Dynamic>));
		show("object field", () -> {a: 1, b: throw "e"});
		show("operand", () -> 1 + (throw "f" : Int));
		show("text", () -> "x" + (throw "g" : String));
		show("chosen", () -> one > 0 ? 5 : throw "h");
		show("not chosen", () -> one > 1 ? 5 : throw "i");
		show("last of a block", () -> { one++; throw "j"; });
	}
}
