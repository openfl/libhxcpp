interface Named {
	function name():String;
}

class Animal implements Named {
	public var legs = 4;

	public function new() {}

	public function name():String {
		return "animal";
	}
}

class Bird extends Animal {}

enum Colour {
	Red;
	Mixed(of:Array<Colour>);
}

/** Safe casts of a null and of what does not fit, one line each **/
class Script {
	static function attempt(name:String, f:() -> Dynamic) {
		Sys.println(name + ": " + try Std.string(f()) catch (e:Dynamic) "refused");
	}

	static function main() {
		var none:Dynamic = null, noAnimal:Animal = null, wrong:Dynamic = "text", bird:Dynamic = new Bird(), animal:Animal = new Animal();
		attempt("null class", () -> cast(none, Animal));
		attempt("null subclass", () -> cast(noAnimal, Bird));
		attempt("null enum", () -> cast(none, Colour));
		attempt("null array", () -> cast(none, Array<Dynamic>));
		attempt("null bytes", () -> cast(none, haxe.io.Bytes));
		attempt("null map", () -> cast(none, haxe.ds.StringMap<Dynamic>));
		attempt("no legs", () -> {
			var a = cast(none, Animal);
			a == null ? 0 : a.legs;
		});
		attempt("bird", () -> cast(bird, Animal).legs);
		attempt("bird named", () -> cast(bird, Named).name());
		attempt("wrong class", () -> cast(wrong, Animal));
		attempt("wrong subclass", () -> cast(animal, Bird));
		attempt("wrong enum", () -> cast(wrong, Colour));
		attempt("wrong bytes", () -> cast(bird, haxe.io.Bytes));
	}
}
