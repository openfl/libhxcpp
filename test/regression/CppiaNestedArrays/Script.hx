// An array inside an array: what a script reads from one can be an array of another type than the script
// says, as an Array<Int> put in an Array<Dynamic> that is then used as an Array<Array<Dynamic>>. Compiled
// code converts it at each read. stdout.txt is what this file prints when it is compiled to C++.
enum Held {
	Some(list:Array<Dynamic>);
	Rows(rows:Array<Array<Int>>);
}

class Item {
	public var n:Int;

	public function new(n:Int)
		this.n = n;

	public function toString():String
		return "item" + n;
}

class Keeper {
	public var any:Array<Dynamic>;
	public var ints:Array<Int>;

	public static var last:Array<Dynamic>;
	public static var floats:Array<Float> = Script.asRows([[1, 2], [3]])[0];

	public function new(any:Array<Dynamic>, ints:Array<Int>) {
		this.any = any;
		this.ints = ints;
	}

	public function size(list:Array<Dynamic>):Int
		return list.length;

	public function second(rows:Array<Array<Dynamic>>):Array<Dynamic>
		return rows[1];

	public function total():Int {
		var n = 0;
		for (i in ints)
			n += i;
		return n;
	}
}

class Script {
	static function say(name:String, f:Void->Dynamic):Void {
		var text = try Std.string(f()) catch (e:Dynamic) "threw " + e;
		Sys.println("  " + name + ": " + text);
	}

	public static function asRows(d:Dynamic):Array<Array<Float>>
		return d;

	static function size(list:Array<Dynamic>):Int
		return list.length;

	static function sum(list:Array<Int>):Int {
		var n = 0;
		for (i in list)
			n += i;
		return n;
	}

	static function at(rows:Array<Array<Dynamic>>, i:Int):Array<Dynamic>
		return rows[i];

	static function main() {
		var names = ["Int", "Float", "String", "Bool", "mixed", "objects"];
		function fresh():Array<Dynamic>
			return [[3, 4], [1.5, 2.5], ["a", "b"], [true, false], ([1, "x"] : Array<Dynamic>), [new Item(1), new Item(2)]];
		for (i in 0...names.length) {
			Sys.println(names[i]);
			var list = fresh();
			var rows:Array<Array<Dynamic>> = cast list;
			say("read", function() return rows[i][1]);
			say("length", function() return rows[i].length);
			say("variable", function() {
				var row = rows[i];
				return row == null ? "null" : row.length + " " + row[0];
			});
			say("loop", function() {
				var k = 0;
				for (row in rows)
					if (k++ == i)
						return row[0] + " " + row.length;
				return "none";
			});
			say("loop in it", function() {
				var out = [];
				for (v in rows[i])
					out.push(Std.string(v));
				return out.join("/");
			});
			say("assigned", function() {
				var row:Array<Dynamic> = [];
				row = rows[i];
				return row.length + " " + row[1];
			});
			say("argument", function() return size(rows[i]));
			say("argument of a method", function() return new Keeper(null, null).size(rows[i]));
			say("argument of a closure", function() {
				var f = function(row:Array<Dynamic>) return row[1];
				return f(rows[i]);
			});
			say("argument of a constructor", function() return new Keeper(rows[i], null).any.length);
			say("argument of the host", function() return Holder.first(rows[i]));
			say("returned", function() return at(rows, i)[1]);
			say("field", function() {
				var keeper = new Keeper(null, null);
				keeper.any = rows[i];
				return keeper.any.length + " " + keeper.any[1];
			});
			say("static", function() {
				Keeper.last = rows[i];
				return Keeper.last.length + " " + Keeper.last[1];
			});
			say("field of the host", function() {
				var holder = new Holder();
				holder.any = rows[i];
				return holder.tell();
			});
			say("static of the host", function() {
				Holder.shared = rows[i];
				return Holder.tellShared();
			});
			say("either", function() return (i % 2 == 0 ? rows[i] : rows[i])[1]);
			say("chosen", function() {
				var row = switch (i) {
					case 0: rows[0];
					case 1: rows[1];
					default: rows[i];
				};
				return row[0];
			});
			say("popped", function() {
				var some:Array<Array<Dynamic>> = cast [list[0], list[i]];
				var row = some.pop();
				return row.length + " " + row[0] + " " + some.pop()[1];
			});
			say("shifted", function() {
				var some:Array<Array<Dynamic>> = cast [list[i], list[0]];
				return some.shift()[1];
			});
			say("from an enum", function() return switch (Some(rows[i])) {
				case Some(row): row.length + " " + row[1];
				default: "none";
			});
			say("from a map", function() {
				var map = new Map<String, Array<Dynamic>>();
				map.set("row", rows[i]);
				var row = map.get("row");
				return row.length + " " + row[1];
			});
			say("from a map as it is", function() {
				var map = new Map<String, Dynamic>();
				map.set("row", list[i]);
				var rows:Map<String, Array<Dynamic>> = cast map;
				return rows.get("row")[1] + " " + rows["row"].length;
			});
			say("three deep", function() {
				var deep:Dynamic = {rows: [list]};
				var k = 0;
				for (some in (deep.rows : Array<Array<Array<Dynamic>>>)) {
					if (some.length != names.length)
						return "length " + some.length;
					for (row in some)
						if (k++ == i)
							return row[1] + " " + row.length;
				}
				return "none";
			});
			say("three deep, read", function() {
				var deep:Array<Array<Array<Dynamic>>> = cast [list];
				return deep[0][i][1] + " " + deep[0].length + " " + deep[0][i].length;
			});
			say("methods", function() return rows[i].join("/") + " " + rows[i].indexOf(rows[i][1]) + " " + rows[i].copy().length + " "
				+ rows[i].slice(1).length + " " + rows[i].concat(rows[i]).length + " " + rows[i].map(function(v) return v).length);
			say("the same", function() return (rows[i] == rows[i]) + " " + (rows[i] == rows[(i + 1) % rows.length]));
			say("grown", function() {
				rows[i].push(rows[i][0]);
				return rows[i].length + " " + list[i].length + " " + rows[i][2];
			});
			say("written", function() {
				rows[i][0] = rows[i][1];
				return rows[i][0] + " " + list[i][0];
			});
			say("as text", function() return Std.string(rows[i]) + " " + rows[i]);
		}

		Sys.println("arrays of one type");
		var list:Array<Dynamic> = [([1, 2] : Array<Dynamic>), [3, 4], ([5.0, 6] : Array<Dynamic>), null];
		var ints:Array<Array<Int>> = cast list;
		say("read", function() return ints[0][1] + ints[1][1] + ints[2][1]);
		say("sum", function() return [for (row in ints) if (row != null) sum(row)].join(","));
		say("sum by the host", function() return Holder.sum(ints[0]) + Holder.sum(ints[2]));
		say("null", function() {
			var row = ints[3];
			return row == null;
		});
		say("past the end", function() {
			var row = ints[9];
			return row == null;
		});
		say("written", function() {
			ints[0][0] = 9;
			ints[0][1] += 5;
			ints[0][1]++;
			return ints[0].join(",") + " " + list[0].join(",");
		});
		say("grown", function() {
			ints[0].push(7);
			return ints[0].length + " " + list[0].length;
		});
		say("replaced", function() {
			ints[1] = [8, 8, 8];
			return ints[1].length + " " + ints[1][2] + " " + ints[2].length;
		});
		say("field", function() {
			var keeper = new Keeper(null, ints[0]);
			return keeper.total() + " " + keeper.ints.length;
		});
		say("field of the host", function() {
			var holder = new Holder();
			holder.ints = ints[0];
			holder.rows = ints;
			return holder.tell();
		});
		say("from an enum", function() return switch (Rows(ints)) {
			case Rows(rows): rows[0][0] + rows[0].length;
			default: 0;
		});
		say("floats", function() {
			var floats = asRows([[1, 2], [0.5]]);
			return (floats[0][1] + 0.5) + " " + floats[1][0] + " " + Keeper.floats.length + " " + (Keeper.floats[1] / 4);
		});
		say("texts", function() {
			var made:Array<Dynamic> = [(["a", "b"] : Array<Dynamic>)];
			var texts:Array<Array<String>> = cast made;
			return texts[0][1] + "!" + texts[0].join("") + texts[0][0].length;
		});
		say("flags", function() {
			var made:Array<Dynamic> = [([true, false] : Array<Dynamic>)];
			var flags:Array<Array<Bool>> = cast made;
			return flags[0][0] && !flags[0][1];
		});
		say("objects", function() {
			var made:Array<Dynamic> = [([new Item(3), new Item(4)] : Array<Dynamic>)];
			var items:Array<Array<Item>> = cast made;
			var n = 0;
			for (row in items)
				for (item in row)
					n += item.n;
			return n + " " + items[0][1].n + " " + items[0].length;
		});
		say("sorted", function() {
			var made:Array<Dynamic> = [[3, 1], [2, 2], [1, 9]];
			var rows:Array<Array<Dynamic>> = cast made;
			rows.sort(function(a, b) return Reflect.compare(a[0], b[0]));
			return [for (row in rows) row.join("/")].join(" ");
		});
		say("filtered", function() {
			var made:Array<Dynamic> = [[3, 1], ["a"], []];
			var rows:Array<Array<Dynamic>> = cast made;
			return rows.filter(function(row) return row.length > 0).map(function(row) return row[0]).join(" ");
		});
	}
}
