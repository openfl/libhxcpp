// Host classes that take a Bool, an Int and a Float, behind an interface with a
// type parameter, which a script calls with a String when the parameter is Dynamic
interface ITake<T> {
	function push(value:T):Int;
	function show():String;
}

class BoolTake implements ITake<Bool> {
	var held:Array<Bool> = [];

	public function new() {}

	public function push(value:Bool):Int {
		return held.push(value);
	}

	public function show():String {
		return "bools " + held.join(",");
	}
}

class IntTake implements ITake<Int> {
	var held:Array<Int> = [];

	public function new() {}

	public function push(value:Int):Int {
		return held.push(value);
	}

	public function show():String {
		return "ints " + held.join(",");
	}
}

class FloatTake implements ITake<Float> {
	var held:Array<Float> = [];

	public function new() {}

	public function push(value:Float):Int {
		return held.push(value);
	}

	public function show():String {
		return "floats " + held.join(",");
	}
}

// As OpenFL's Vector: the type parameter picks the class, and Dynamic picks the
// first, which takes a Bool
@:multiType(T)
abstract Take<T>(ITake<T>) {
	public function new():Void;

	public inline function push(value:T):Int {
		return this.push(value);
	}

	public inline function show():String {
		return this.show();
	}

	@:to static inline function toBoolTake<T:Bool>(t:ITake<T>):BoolTake {
		return new BoolTake();
	}

	@:to static inline function toIntTake<T:Int>(t:ITake<T>):IntTake {
		return new IntTake();
	}

	@:to static inline function toFloatTake<T:Float>(t:ITake<T>):FloatTake {
		return new FloatTake();
	}
}

class Pushes {
	// The script's calls, made by compiled code through the interface, as the
	//  script's calls through the abstract go. Compiled code calling BoolTake's own
	//  push with a String converts it as C++ does, by whether it is null
	public static function run(say:String->Void) {
		var bools:ITake<Dynamic> = cast new BoolTake();
		bools.push("two");
		bools.push("1");
		var word = "two";
		bools.push(word);
		var one = "1";
		bools.push(one);
		var none:String = null;
		bools.push(none);
		say(bools.show());

		var ints:ITake<Dynamic> = cast new IntTake();
		ints.push("7");
		ints.push("x");
		var seven = "7";
		ints.push(seven);
		ints.push(none);
		say(ints.show());

		var floats:ITake<Dynamic> = cast new FloatTake();
		floats.push("2.5");
		var half = "0.5";
		floats.push(half);
		floats.push(none);
		say(floats.show());
	}
}
