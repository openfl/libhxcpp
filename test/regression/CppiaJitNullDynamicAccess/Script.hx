// Each use is tried on a null and then on a value, so that the same jitted
// code is seen to throw for the one and to answer for the other. The nulls
// arrive as arguments, where nothing knows them to be null.
class Script {
	static final uses = [
		"length", "field = Int", "field = Float", "field = String", "field = Bool", "field = object", "used field = Int", "field++", "used field++",
		"used --field", "field += Int", "used field += String", "field *= Float", "field &= Int", "structure field = Int", "structure field = String",
		"structure field++", "structure field += Int", "index", "index = Int", "index++", "used index++", "index += Int", "index *= Float"
	];

	static function use(what:String, list:Array<Dynamic>, value:Dynamic, point:{x:Int, name:String}, items:Dynamic):Dynamic {
		switch (what) {
			case "length":
				return list.length;

			case "field = Int":
				value.count = 3;
				return value.count;
			case "field = Float":
				value.ratio = 1.5;
				return value.ratio;
			case "field = String":
				value.label = "a";
				return value.label;
			case "field = Bool":
				value.flag = true;
				return value.flag;
			case "field = object":
				value.other = [7];
				return value.other;
			case "used field = Int":
				return value.count = 4;
			case "field++":
				value.count++;
				return value.count;
			case "used field++":
				return value.count++;
			case "used --field":
				return --value.count;
			case "field += Int":
				value.count += 2;
				return value.count;
			case "used field += String":
				return value.label += "!";
			case "field *= Float":
				value.ratio *= 2;
				return value.ratio;
			case "field &= Int":
				value.count &= 5;
				return value.count;

			case "structure field = Int":
				point.x = 5;
				return point.x;
			case "structure field = String":
				point.name = "b";
				return point.name;
			case "structure field++":
				point.x++;
				return point.x;
			case "structure field += Int":
				point.x += 2;
				return point.x;

			case "index":
				return items[0];
			case "index = Int":
				items[0] = 3;
				return items[0];
			case "index++":
				items[0]++;
				return items[0];
			case "used index++":
				return items[0]++;
			case "index += Int":
				items[0] += 2;
				return items[0];
			case "index *= Float":
				items[0] *= 1.5;
				return items[0];
		}
		return "no such use";
	}

	static function all(list:Array<Dynamic>, value:Dynamic, point:{x:Int, name:String}, items:Dynamic) {
		for (what in uses) {
			try {
				Sys.println(what + ": " + use(what, list, value, point, items));
			} catch (e:Dynamic) {
				Sys.println(what + ": caught " + e);
			}
		}
	}

	static function main() {
		Sys.println("null");
		all(null, null, null, null);
		Sys.println("value");
		all([1, "two"], {count: 0, ratio: 0.5, label: "", flag: false, other: null}, {x: 1, name: "a"}, [10, 20]);
	}
}
