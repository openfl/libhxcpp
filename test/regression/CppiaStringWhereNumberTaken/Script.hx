import HostSide;

// HostSide.Pushes.run, as a script: a String where a host method takes a Bool, an
// Int or a Float, which only a Dynamic parameter lets through
class Script {
	static function main() {
		var bools = new Take<Dynamic>();
		bools.push("two");
		bools.push("1");
		var word = "two";
		bools.push(word);
		var one = "1";
		bools.push(one);
		var none:String = null;
		bools.push(none);
		Sys.println(bools.show());

		var ints:ITake<Dynamic> = cast new IntTake();
		ints.push("7");
		ints.push("x");
		var seven = "7";
		ints.push(seven);
		ints.push(none);
		Sys.println(ints.show());

		var floats:ITake<Dynamic> = cast new FloatTake();
		floats.push("2.5");
		var half = "0.5";
		floats.push(half);
		floats.push(none);
		Sys.println(floats.show());
	}
}
