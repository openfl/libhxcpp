// The host and the script each compile these types, under names of their own:
// a script class named as a host class would run the host's compiled code.
#if cppia
typedef Run = ScriptRun;
#else
typedef Run = HostRun;
#end

class #if cppia ScriptRun #else HostRun #end
{
	static function show(label:String, o:Dynamic):Void
		Sys.println(label + ": " + Reflect.fields(o).join(","));

	static function values(o:Dynamic):String
		return [for (f in Reflect.fields(o)) Reflect.field(o, f)].join(",");

	// A literal's own fields as a set: compiled code lists them in an order of its own
	static function literalThenAdded(o:Dynamic, literalCount:Int):String
	{
		var fields = Reflect.fields(o);
		var literal = fields.slice(0, literalCount);
		literal.sort(Reflect.compare);
		return literal.join(",") + " then " + fields.slice(literalCount).join(",");
	}

	// n names, each "k" and a number below n, in an order unlike the sorted one
	// and unlike any hash's
	static function scrambled(n:Int):Array<String>
		return [for (i in 0...n) "k" + ((i * 37 + 11) % n)];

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

	public static function run():Void
	{
		var o:Dynamic = {};
		o.c = 1;
		o.a = 2;
		o.b = 3;
		show("added", o);
		o.a = 20;
		show("set again", o);
		Reflect.setField(o, "d", 4);
		show("Reflect.setField", o);
		Sys.println("deleteField c: " + Reflect.deleteField(o, "c"));
		Sys.println("deleteField c again: " + Reflect.deleteField(o, "c"));
		Sys.println("hasField c: " + Reflect.hasField(o, "c") + ", a: " + Reflect.hasField(o, "a"));
		show("deleted", o);
		o.c = 30;
		show("added again", o);
		Sys.println("values: " + values(o));
		show("empty", {});
		show("null", null);

		var one:Dynamic = {};
		one.only = 1;
		show("one field", one);
		Reflect.deleteField(one, "only");
		show("one field deleted", one);
		one.only = 2;
		one.next = 3;
		show("after the last was deleted", one);

		var literal:Dynamic = {z: 1, y: 2, x: 3};
		literal.w = 4;
		literal.v = 5;
		Sys.println("literal: " + literalThenAdded(literal, 3));
		literal.x = 30;
		Sys.println("literal set again: " + literalThenAdded(literal, 3));
		Reflect.deleteField(literal, "y");
		Sys.println("literal field deleted: " + literalThenAdded(literal, 2));
		literal.y = 6;
		Sys.println("literal field added again: " + literalThenAdded(literal, 2));
		Sys.println("literal values: x " + literal.x + ", y " + literal.y + ", z " + literal.z + ", w " + literal.w + ", v " + literal.v);
		#if cppia
		// A script builds a literal by adding its fields, as declared
		show("script literal", {z: 1, y: 2, x: 3});
		#end

		// An object no field was deleted from is listed in one walk. Once one
		// was, each field is put in a place by its order: up to 128 places on
		// the stack, more on the heap, one for each order since the first
		// field's. Moving the middle field to the end takes one more
		for (n in [1, 2, 127, 128, 129, 300])
		{
			var names = scrambled(n);
			var big:Dynamic = {};
			for (name in names)
				Reflect.setField(big, name, name);
			var listedInOrder = Reflect.fields(big).join(",") == names.join(",");
			var valuesMatch = true;
			for (name in names)
				if (Reflect.field(big, name) != name)
					valuesMatch = false;
			var middle = names[n >> 1];
			Reflect.deleteField(big, middle);
			Reflect.setField(big, middle, middle);
			var expected = names.filter(name -> name != middle);
			expected.push(middle);
			var movedInOrder = Reflect.fields(big).join(",") == expected.join(",");
			Sys.println(n + " fields in the order added: " + listedInOrder + ", values " + valuesMatch + ", middle moved to the end: " + movedInOrder);
		}

		// Every third field, or every other, deleted, then added again: those go to the end
		for (test in [{n: 60, every: 3}, {n: 100, every: 2}])
		{
			var names = scrambled(test.n);
			var churned:Dynamic = {};
			for (name in names)
				Reflect.setField(churned, name, name);
			var kept = [];
			var moved = [];
			for (i in 0...names.length)
			{
				if (i % test.every == 0)
				{
					Reflect.deleteField(churned, names[i]);
					moved.push(names[i]);
				}
				else
					kept.push(names[i]);
			}
			for (name in moved)
				Reflect.setField(churned, name, name + "!");
			var expected = kept.concat(moved);
			Sys.println(test.n + " fields, 1 in " + test.every + " deleted and added again: " + (Reflect.fields(churned).join(",") == expected.join(","))
				+ ", count " + Reflect.fields(churned).length + ", value " + Reflect.field(churned, names[0]));
		}

		var copy:Dynamic = Reflect.copy(o);
		show("Reflect.copy", copy);
		Sys.println("copy values: " + values(copy));
		copy.e = 5;
		copy.a = 21;
		Sys.println("copy is apart: " + Reflect.hasField(o, "e") + " " + o.a);
		var literalCopy:Dynamic = Reflect.copy(literal);
		Sys.println("copy of a literal lists as it: " + (Reflect.fields(literalCopy).join(",") == Reflect.fields(literal).join(",")));

		var parsed:Dynamic = haxe.Json.parse('{"b":1,"a":{"y":1,"x":2},"c":3}');
		show("Json.parse", parsed);
		show("Json.parse inner", parsed.a);
		Sys.println("Json.stringify: " + haxe.Json.stringify(o));

		var access:haxe.DynamicAccess<Int> = {};
		access["two"] = 2;
		access["one"] = 1;
		access["three"] = 3;
		Sys.println("DynamicAccess keys: " + access.keys().join(","));

		Sys.println(model(3000, 7));
	}
}
