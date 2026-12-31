import Arrays.Item;

// Reads, writes, grows and measures each array as an array of every type
class Pairs {
	static inline final AT = 2;

	static function asBytes(a:Array<cpp.UInt8>, use:Int):Dynamic {
		switch (use) {
			case 0:
				// Typed: read as a Dynamic it is the array's own element
				var value:cpp.UInt8 = a[AT];
				return value;
			case 1: a[AT] = 7;
			case 2: a.push(7);
			case _: return a.length;
		}
		return null;
	}

	static function asBools(a:Array<Bool>, use:Int):Dynamic {
		switch (use) {
			case 0:
				var value:Bool = a[AT];
				return value;
			case 1: a[AT] = true;
			case 2: a.push(true);
			case _: return a.length;
		}
		return null;
	}

	static function asInts(a:Array<Int>, use:Int):Dynamic {
		switch (use) {
			case 0:
				var value:Int = a[AT];
				return value;
			case 1: a[AT] = 7;
			case 2: a.push(7);
			case _: return a.length;
		}
		return null;
	}

	static function asSingles(a:Array<cpp.Float32>, use:Int):Dynamic {
		switch (use) {
			case 0:
				var value:cpp.Float32 = a[AT];
				return value;
			case 1: a[AT] = 7.5;
			case 2: a.push(7.5);
			case _: return a.length;
		}
		return null;
	}

	static function asFloats(a:Array<Float>, use:Int):Dynamic {
		switch (use) {
			case 0:
				var value:Float = a[AT];
				return value;
			case 1: a[AT] = 7.5;
			case 2: a.push(7.5);
			case _: return a.length;
		}
		return null;
	}

	static function asStrings(a:Array<String>, use:Int):Dynamic {
		switch (use) {
			case 0:
				var value:String = a[AT];
				return value;
			case 1: a[AT] = "seven";
			case 2: a.push("seven");
			case _: return a.length;
		}
		return null;
	}

	static function asItems(a:Array<Item>, use:Int):Dynamic {
		switch (use) {
			case 0:
				var value:Item = a[AT];
				return value;
			case 1: a[AT] = new Item("seven");
			case 2: a.push(new Item("seven"));
			case _: return a.length;
		}
		return null;
	}

	static function asDynamics(a:Array<Dynamic>, use:Int):Dynamic {
		switch (use) {
			case 0:
				var value:Dynamic = a[AT];
				return value;
			case 1: a[AT] = 7;
			case 2: a.push(7);
			case _: return a.length;
		}
		return null;
	}

	static final types = ["bytes", "bools", "ints", "singles", "floats", "strings", "items"];

	static function use(array:String, type:String, what:Int):Dynamic {
		var a:Array<Int> = switch (array) {
			case "bytes": untyped Arrays.bytes;
			case "bools": untyped Arrays.bools;
			case "ints": Arrays.ints;
			case "singles": untyped Arrays.singles;
			case "floats": untyped Arrays.floats;
			case "strings": untyped Arrays.strings;
			case _: untyped Arrays.items;
		}
		return switch (type) {
			case "bytes": asBytes(untyped a, what);
			case "bools": asBools(untyped a, what);
			case "ints": asInts(a, what);
			case "singles": asSingles(untyped a, what);
			case "floats": asFloats(untyped a, what);
			case "strings": asStrings(untyped a, what);
			case "items": asItems(untyped a, what);
			case _: asDynamics(untyped a, what);
		}
	}

	// The array's own type, on a copy, which has no guard round it
	static function same(type:String, what:Int):Dynamic
		return switch (type) {
			case "bytes": asBytes(Arrays.bytes.copy(), what);
			case "bools": asBools(Arrays.bools.copy(), what);
			case "ints": asInts(Arrays.ints.copy(), what);
			case "singles": asSingles(Arrays.singles.copy(), what);
			case "floats": asFloats(Arrays.floats.copy(), what);
			case "strings": asStrings(Arrays.strings.copy(), what);
			case _: asItems(Arrays.items.copy(), what);
		}

	static function results(call:Int->Dynamic):Array<String> {
		var results = [];
		for (what in 0...4) {
			Arrays.reset();
			var result = try Std.string(call(what)) catch (e:Dynamic) Std.string(e);
			if (!Arrays.intact())
				result += " and wrote past the array";
			results.push(result);
		}
		return results;
	}

	static function main() {
		var refused = 0;
		for (array in types)
			for (type in types) {
				if (array == type)
					continue;
				var results = results(what -> use(array, type, what));
				if (results.filter(r -> r == "Invalid Cast").length == results.length)
					refused++;
				else
					Sys.println('  $array as $type: ${results.join(", ")}');
			}
		Sys.println('  $refused of ${types.length * (types.length - 1)} pairs refused');
		for (type in types)
			Sys.println('  $type: ${results(what -> same(type, what)).join(", ")}');
		// Haxe converts between an array of a type and an Array<Dynamic>
		for (array in types)
			Sys.println('  $array as dynamics: ${results(what -> use(array, "dynamics", what)).join(", ")}');
		Sys.println('  dynamics as ints: ${results(what -> asInts(untyped Arrays.dynamics, what)).join(", ")}');
		Sys.println('  dynamics as floats: ${results(what -> asFloats(untyped Arrays.dynamics, what)).join(", ")}');
	}
}
