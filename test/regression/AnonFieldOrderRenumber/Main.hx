// With HXCPP_HASH_ORDER_LIMIT a map numbers the keys added to it again from 0
// once it has given out that many orders, which without it takes 4 billion
// keys. Reflect.fields must list an object's fields in the order they were
// first added across that, with fewer live fields than the limit and more.
class Main
{
	// Random adds, sets and deletes of 24 names, checked after each step against
	// a list of the names in the order they were first added. A StringMap with
	// the same keys, of Int and String values, must keep all of them too
	static function model(steps:Int, seed:Int):String
	{
		var o:Dynamic = {};
		var map = new haxe.ds.StringMap<Dynamic>();
		var order:Array<String> = [];
		var expected = new Map<String, Int>();
		var state = seed;
		var mismatches = 0;
		for (step in 0...steps)
		{
			state = (state * 1103515245 + 12345) & 0x7fffffff;
			var name = "n" + (state % 24);
			if ((state >> 8) % 3 == 0)
			{
				var had = order.remove(name);
				if (Reflect.deleteField(o, name) != had)
					mismatches++;
				map.remove(name);
				expected.remove(name);
			}
			else
			{
				if (order.indexOf(name) < 0)
					order.push(name);
				Reflect.setField(o, name, step);
				map.set(name, (step & 1) == 0 ? (step : Dynamic) : ("s" + step : Dynamic));
				expected.set(name, step);
			}
			if (Reflect.fields(o).join(",") != order.join(","))
				mismatches++;
		}
		for (name in order)
			if (Reflect.field(o, name) != expected.get(name))
				mismatches++;
		var keys = [for (k in map.keys()) k];
		keys.sort(Reflect.compare);
		var names = order.copy();
		names.sort(Reflect.compare);
		if (keys.join(",") != names.join(","))
			mismatches++;
		return "model of " + steps + " steps: " + mismatches + " mismatches";
	}

	static function show(label:String, o:Dynamic):Void
		Sys.println(label + ": " + Reflect.fields(o).join(","));

	static function main()
	{
		var o:Dynamic = {};
		for (name in ["e", "d", "c", "b", "a"])
			Reflect.setField(o, name, name);
		show("five", o);
		// Each delete and add takes an order: the eighth is the last before they are numbered again
		for (i in 0...20)
		{
			var first = Reflect.fields(o)[0];
			Reflect.deleteField(o, first);
			Reflect.setField(o, first, i);
			show("moved " + first, o);
		}
		var wide:Dynamic = {};
		for (i in 0...12)
			Reflect.setField(wide, "w" + (11 - i), i);
		show("twelve, past the limit", wide);
		Reflect.deleteField(wide, "w6");
		wide.w6 = 99;
		show("w6 moved", wide);
		Sys.println("w6 " + wide.w6 + ", w11 " + wide.w11 + ", w0 " + wide.w0);
		Sys.println(model(3000, 7));
		Sys.println(model(3000, 12345));
	}
}
