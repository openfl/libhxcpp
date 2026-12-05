import HostThing.HostKind;
import haxe.ds.IntMap;
import haxe.ds.StringMap;
import haxe.ds.Vector;
import haxe.io.Bytes;

interface IThing {
	function act():Int;
}

enum Kind {
	One;
	Two(n:Int);
}

class Plain implements IThing {
	public var field:Int = 7;
	public var other:Plain;

	public function new() {}

	public function method():Int {
		return field + 1;
	}

	public function act():Int {
		return 3;
	}
}

class Sub extends HostThing {
	public var count:Int = 1;

	public function own():Int {
		return count + 1;
	}
}

// Each use is tried on a null and then on a value, so that the same code is
// seen to throw for the one and to answer for the other. The nulls arrive as
// arguments, where nothing knows them to be null.
class Script {
	static final objectUses = [
		"field", "field =", "field +=", "field++", "method", "method as a value", "field of a field", "method of a field", "interface method",
		"enum switch"
	];

	static function onObjects(what:String, plain:Plain, holder:Plain, thing:IThing, kind:Kind):Dynamic {
		switch (what) {
			case "field":
				return plain.field;
			case "field =":
				plain.field = 2;
				return plain.field;
			case "field +=":
				return plain.field += 2;
			case "field++":
				plain.field++;
				return plain.field;
			case "method":
				return plain.method();
			case "method as a value":
				var f = plain.method;
				return f();
			case "field of a field":
				return holder.other.field;
			case "method of a field":
				return holder.other.method();
			case "interface method":
				return thing.act();
			case "enum switch":
				switch (kind) {
					case One:
						return "One";
					case Two(n):
						return "Two " + n;
				}
		}
		return "no such use";
	}

	static final hostUses = [
		"host field", "host field =", "host method", "host method as a value", "subclass field", "subclass method", "subclass host field",
		"subclass host method", "host enum switch", "Bytes get", "Bytes length"
	];

	static function onHostObjects(what:String, host:HostThing, sub:Sub, kind:HostKind, bytes:Bytes):Dynamic {
		switch (what) {
			case "host field":
				return host.value;
			case "host field =":
				host.value = 9;
				return host.value;
			case "host method":
				return host.method();
			case "host method as a value":
				var f = host.method;
				return f();
			case "subclass field":
				return sub.count;
			case "subclass method":
				return sub.own();
			case "subclass host field":
				return sub.value;
			case "subclass host method":
				return sub.method();
			case "host enum switch":
				switch (kind) {
					case Solo:
						return "Solo";
					case Pair(n):
						return "Pair " + n;
				}
			case "Bytes get":
				return bytes.get(0);
			case "Bytes length":
				return bytes.length;
		}
		return "no such use";
	}

	static final arrayUses = [
		"Array<Int> read", "Array<Int> write", "Array<Int> ++", "Array<Int> length", "Array<Int> push", "Array<Int> pop", "Array<Int> for",
		"Array<Int> join", "Array<Int> copy", "Array<Int> concat", "Array<Int> map", "Array<Int> indexOf", "Array<Int> sort", "Array<Int> iterator",
		"Array<Float> read", "Array<Float> push", "Array<String> read", "Array<String> push", "Array<Plain> read", "Array<Plain> push",
		"Array<Plain> length", "Array<Dynamic> read", "Array<Dynamic> push", "Array<Dynamic> length", "Vector read", "Vector length"
	];

	static function onArrays(what:String, list:Array<Int>, floats:Array<Float>, names:Array<String>, items:Array<Plain>, anyList:Array<Dynamic>,
			vector:Vector<Int>):Dynamic {
		switch (what) {
			case "Array<Int> read":
				return list[0];
			case "Array<Int> write":
				list[0] = 5;
				return list[0];
			case "Array<Int> ++":
				list[0]++;
				return list[0];
			case "Array<Int> length":
				return list.length;
			case "Array<Int> push":
				return list.push(4);
			case "Array<Int> pop":
				return list.pop();
			case "Array<Int> for":
				var total = 0;
				for (v in list)
					total += v;
				return total;
			case "Array<Int> join":
				return list.join(",");
			case "Array<Int> copy":
				return list.copy();
			case "Array<Int> concat":
				return list.concat([1]);
			case "Array<Int> map":
				return list.map(function(v) return v + 1);
			case "Array<Int> indexOf":
				return list.indexOf(2);
			case "Array<Int> sort":
				list.sort(function(a, b) return b - a);
				return list;
			case "Array<Int> iterator":
				return list.iterator().hasNext();
			case "Array<Float> read":
				return floats[0];
			case "Array<Float> push":
				return floats.push(1.5);
			case "Array<String> read":
				return names[0];
			case "Array<String> push":
				return names.push("b");
			case "Array<Plain> read":
				return items[0].field;
			case "Array<Plain> push":
				return items.push(new Plain());
			case "Array<Plain> length":
				return items.length;
			case "Array<Dynamic> read":
				return anyList[0];
			case "Array<Dynamic> push":
				return anyList.push(1);
			case "Array<Dynamic> length":
				return anyList.length;
			case "Vector read":
				return vector[0];
			case "Vector length":
				return vector.length;
		}
		return "no such use";
	}

	static final otherUses = [
		"Map get", "Map []", "Map [] =", "Map for", "StringMap get", "StringMap set", "IntMap exists", "structure field", "structure field =",
		"Dynamic field", "Dynamic field =", "Dynamic method", "Dynamic index", "Iterator hasNext"
	];

	static function onOthers(what:String, map:Map<String, Int>, stringMap:StringMap<Int>, intMap:IntMap<Int>, point:{x:Int}, any:Dynamic, items:Dynamic,
			iterator:Iterator<Int>):Dynamic {
		switch (what) {
			case "Map get":
				return map.get("a");
			case "Map []":
				return map["a"];
			case "Map [] =":
				map["b"] = 2;
				return map["b"];
			case "Map for":
				var total = 0;
				for (v in map)
					total += v;
				return total;
			case "StringMap get":
				return stringMap.get("a");
			case "StringMap set":
				stringMap.set("b", 2);
				return stringMap.get("b");
			case "IntMap exists":
				return intMap.exists(1);
			case "structure field":
				return point.x;
			case "structure field =":
				point.x = 2;
				return point.x;
			case "Dynamic field":
				return any.field;
			case "Dynamic field =":
				any.field = 2;
				return any.field;
			case "Dynamic method":
				return any.method();
			case "Dynamic index":
				return items[0];
			case "Iterator hasNext":
				return iterator.hasNext();
		}
		return "no such use";
	}

	static function each(uses:Array<String>, use:String->Dynamic) {
		for (what in uses) {
			try {
				Sys.println(what + ": " + use(what));
			} catch (e:Dynamic) {
				Sys.println(what + ": caught " + e);
			}
		}
	}

	static function main() {
		Sys.println("null");
		var alone = new Plain();
		each(objectUses, what -> onObjects(what, null, alone, null, null));
		each(hostUses, what -> onHostObjects(what, null, null, null, null));
		each(arrayUses, what -> onArrays(what, null, null, null, null, null, null));
		each(otherUses, what -> onOthers(what, null, null, null, null, null, null, null));

		Sys.println("value");
		var plain = new Plain();
		var holder = new Plain();
		holder.other = plain;
		each(objectUses, what -> onObjects(what, plain, holder, plain, Two(4)));

		var bytes = Bytes.ofString("A");
		var host = new HostThing();
		var sub = new Sub();
		each(hostUses, what -> onHostObjects(what, host, sub, Pair(2), bytes));

		var list = [1, 2, 3];
		var floats = [0.5];
		var names = ["a"];
		var items = [new Plain()];
		var anyList:Array<Dynamic> = [1, "two"];
		var vector = Vector.fromArrayCopy([9, 8]);
		each(arrayUses, what -> onArrays(what, list, floats, names, items, anyList, vector));

		var map = ["a" => 1];
		var stringMap = new StringMap<Int>();
		stringMap.set("a", 1);
		var intMap = new IntMap<Int>();
		intMap.set(1, 1);
		var point = {x: 1};
		var any = new Plain();
		var numbers = [1];
		each(otherUses, what -> onOthers(what, map, stringMap, intMap, point, any, [10, 20], numbers.iterator()));
	}
}
