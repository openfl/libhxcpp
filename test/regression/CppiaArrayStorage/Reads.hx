// The length read in every way a script reads it, and changed in the ways it can
class Reads {
	static function lengths(what:String, length:Int, asFloat:Float, asDynamic:Dynamic)
		Sys.println('  $what: $length, ${asFloat + 0.5}, $asDynamic');

	static function main() {
		var ints = Arrays.ints, floats = Arrays.floats, bools = Arrays.bools, strings = Arrays.strings, items = Arrays.items,
			dynamics = Arrays.dynamics;
		var text:String = Arrays.text;
		lengths("ints", ints.length, ints.length, ints.length);
		lengths("floats", floats.length, floats.length, floats.length);
		lengths("bools", bools.length, bools.length, bools.length);
		lengths("strings", strings.length, strings.length, strings.length);
		lengths("items", items.length, items.length, items.length);
		lengths("dynamics", dynamics.length, dynamics.length, dynamics.length);
		lengths("text", text.length, text.length, text.length);

		var count = 0, i = 0;
		while (i < ints.length)
			count += ints[i++];
		Sys.println('  a loop to the length: $count');

		var own = [1, 2, 3];
		own.push(4);
		var pushed = own.length;
		own.resize(2);
		Sys.println('  pushed to $pushed, resized to ${own.length}, $own');
		own.resize(5);
		Sys.println('  resized to ${own.length}, $own');

		// By name there is no such field to set
		var byName:Dynamic = own;
		byName.length = 100;
		Reflect.setField(byName, "length", 200);
		try
			Reflect.setField(Arrays.text, "length", 200)
		catch (e:Dynamic) {}
		text = Arrays.text;
		Sys.println('  set by name: ${own.length}, ${text.length}');
	}
}
