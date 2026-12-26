import Arrays.Item;

// Everything a script can do with an array, on an array of another type and on one of
// the type it says
class Calls {
	static function onFloats(call:String, a:Array<Float>):Dynamic {
		switch (call) {
			case "a[i]": return a[1];
			case "a[i] = v": a[1] = 7.5;
			case "a[i] = v as a value": return a[1] = 7.5;
			case "a[i] = v past the end": a[5] = 7.5;
			case "a[i] += v": a[1] += 7.5;
			case "a[i] /= v": a[1] /= 2;
			case "a[i]++": return a[1]++;
			case "--a[i]": return --a[1];
			case "unsafeGet": return cpp.NativeArray.unsafeGet(a, 1);
			case "unsafeSet": cpp.NativeArray.unsafeSet(a, 1, 7.5);
			case "setSize": cpp.NativeArray.setSize(a, 2);
			case "blit": cpp.NativeArray.blit(a, 0, [7.5, 8.5], 0, 2);
			case "blit from": cpp.NativeArray.blit([7.5, 8.5], 0, a, 0, 2);
			case "length": return a.length;
			case "push": a.push(7.5);
			case "pop": return a.pop();
			case "shift": return a.shift();
			case "unshift": a.unshift(7.5);
			case "insert": a.insert(1, 7.5);
			case "remove": return a.remove(1.5);
			case "contains": return a.contains(1.5);
			case "indexOf": return a.indexOf(1.5);
			case "lastIndexOf": return a.lastIndexOf(1.5);
			case "concat": return a.concat([7.5]);
			case "concat to": return [7.5].concat(a);
			case "copy": return a.copy();
			case "slice": return a.slice(1, 3);
			case "splice": return a.splice(1, 2);
			case "reverse": a.reverse();
			case "sort": a.sort((x, y) -> x < y ? 1 : -1);
			case "join": return a.join(" ");
			case "toString": return a.toString();
			case "resize": a.resize(2);
			case "map": return a.map(v -> v + 1);
			case "filter": return a.filter(v -> v > 1);
			case "iterator": return a.iterator().next();
			case "keyValueIterator": return a.keyValueIterator().next().value;
			case "for in":
				var sum = 0.0;
				for (v in a)
					sum += v;
				return sum;
			case _: throw "Unknown call";
		}
		return null;
	}

	static final calls = [
		"a[i]", "a[i] = v", "a[i] = v as a value", "a[i] = v past the end", "a[i] += v", "a[i] /= v", "a[i]++", "--a[i]",
		"unsafeGet", "unsafeSet", "setSize", "blit", "length", "push", "pop", "shift", "unshift", "insert",
		"remove", "contains", "indexOf", "lastIndexOf", "concat", "concat to", "copy", "slice", "splice", "reverse",
		"sort", "join", "toString", "resize", "map", "filter", "iterator", "keyValueIterator", "for in"
	];

	// The functions Bytes reads and writes its array with
	static function onBytes(call:String, a:haxe.io.BytesData):Dynamic {
		switch (call) {
			case "get byte": return untyped __global__.__hxcpp_memory_get_byte(a, 0);
			case "get i16": return untyped __global__.__hxcpp_memory_get_i16(a, 0);
			case "get ui16": return untyped __global__.__hxcpp_memory_get_ui16(a, 0);
			case "get i32": return untyped __global__.__hxcpp_memory_get_i32(a, 0);
			case "get ui32": return untyped __global__.__hxcpp_memory_get_ui32(a, 0);
			case "get float": return untyped __global__.__hxcpp_memory_get_float(a, 0);
			case "set byte": untyped __global__.__hxcpp_memory_set_byte(a, 0, 7);
			case "set i16": untyped __global__.__hxcpp_memory_set_i16(a, 0, 7);
			case "set ui16": untyped __global__.__hxcpp_memory_set_ui16(a, 0, 7);
			case "set i32": untyped __global__.__hxcpp_memory_set_i32(a, 0, 7);
			case "set ui32": untyped __global__.__hxcpp_memory_set_ui32(a, 0, 7);
			case "set float": untyped __global__.__hxcpp_memory_set_float(a, 0, 7.5);
			case _: throw "Unknown call";
		}
		return null;
	}

	static final byteCalls = [
		"get byte", "get i16", "get ui16", "get i32", "get ui32", "get float", "set byte", "set i16", "set ui16", "set i32", "set ui32",
		"set float"
	];

	// A script has no type for the host's array of Int64s, and calls it one of objects
	static function onInt64s(call:String, a:Array<haxe.Int64>):Dynamic {
		switch (call) {
			case "length": return a.length;
			case "a[i]": return a[1];
			case "a[i] as a String": return "" + a[1];
			case "a[i] past the end": return a[5];
			case "for in": return [for (v in a) haxe.Int64.toInt(v)].join(" ");
			case "join": return a.join(" ");
			case "toString": return a.toString();
			case "reverse": a.reverse();
			case "resize": a.resize(2);
			case "setSize": cpp.NativeArray.setSize(a, 4);
			case "blit from": var to = [haxe.Int64.ofInt(7)]; cpp.NativeArray.blit(to, 1, a, 1, 2); return to.join(" ");
			case "a[i] = v": a[1] = haxe.Int64.ofInt(7);
			case "push": a.push(haxe.Int64.ofInt(7));
			case "pop": return a.pop();
			case "copy": return a.copy();
			case "indexOf": return a.indexOf(a[1]);
			case _: throw "Unknown call";
		}
		return a.toString();
	}

	static final int64Calls = [
		"length", "a[i]", "a[i] as a String", "a[i] past the end", "for in", "join", "toString", "reverse", "resize", "setSize",
		"blit from", "a[i] = v", "push", "pop", "copy", "indexOf"
	];

	static function use(name:String, calls:Array<String>, refused:Bool, call:String->Dynamic) {
		var wrong = [];
		for (what in calls) {
			Arrays.reset();
			var result = try {
				call(what);
				"passed";
			} catch (e:Dynamic) Std.string(e);
			if (!Arrays.intact())
				result += " and wrote past the array";
			else if (refused && Arrays.changed() != 0)
				result += " and changed the array";
			if (result != (refused ? "Invalid Cast" : "passed"))
				wrong.push('$what: $result');
		}
		Sys.println('  $name: ${wrong.length == 0 ? '${calls.length} calls, all ${refused ? "refused" : "passed"}' : wrong.join(", ")}');
	}

	static function main() {
		use("bytes as floats", calls, true, call -> onFloats(call, untyped Arrays.bytes));
		use("items as floats", calls, true, call -> onFloats(call, untyped Arrays.items));
		use("floats", calls, false, call -> onFloats(call, Arrays.floats.copy()));
		use("strings as bytes", byteCalls, true, call -> onBytes(call, untyped Arrays.strings));
		use("bytes", byteCalls, false, call -> onBytes(call, Arrays.bytes));
		// An object that is no array at all
		var item = new Item("no array");
		use("an item as floats", calls, true, call -> onFloats(call, untyped item));
		// A blit converts the array it copies from. An object that is none has no elements
		for (from in ["bytes", "strings", "an item"])
			use('a blit from $from to floats', ["blit from"], false, call -> onFloats(call, switch (from) {
				case "bytes": untyped Arrays.bytes;
				case "strings": untyped Arrays.strings;
				case _: untyped item;
			}));
		for (what in int64Calls) {
			Arrays.reset();
			var result = try Std.string(onInt64s(what, Arrays.int64s)) catch (e:Dynamic) Std.string(e);
			Sys.println('  int64s, $what: $result');
		}
	}
}
