// The host and the script each compile these types, under names of their own:
// a script class named as a host class would run the host's compiled code.
#if cppia
typedef Run = ScriptRun;
typedef Kind = ScriptKind;
#else
typedef Run = HostRun;
typedef Kind = HostKind;
#end

enum #if cppia ScriptKind #else HostKind #end
{
	One;
	Two;
}

class #if cppia ScriptRun #else HostRun #end
{
	// Read from arrays, so that no branch is a constant the compiler folds
	static var ints = [3, -7, 2147483647];
	static var floats = [0.5, -2.25];
	static var noted = 0;

	static function asFloat(i:Int):Float
		return i;

	static function note(v:Int):Void
		noted += v;

	static function show(c:Bool, label:String, value:Dynamic):Void
		Sys.println((c ? "true " : "false ") + label + ": " + value);

	public static function run():Void
	{
		for (c in [true, false])
		{
			var i = ints[0];
			var j = ints[1];
			var big = ints[2];
			var x = floats[0];
			var y = floats[1];

			// Floats in compares and arithmetic
			show(c, "float <", (c ? asFloat(i) + 4294967296.0 : asFloat(i)) < 1e6);
			show(c, "float ==", (c ? x : y) == 0.5);
			show(c, "float >=", (c ? x * 2 : y) >= 1.0);
			show(c, "float +", (c ? x : y) + 1.0);
			show(c, "float * float", (c ? x : y) * (c ? 4.0 : 2.0));
			show(c, "float /", (c ? x : y) / 2);
			show(c, "float negated", -(c ? x : y));
			var sum = 0.0;
			for (n in 0...4)
				sum += c ? x * n : y;
			show(c, "float +=", sum);

			// Ints
			show(c, "int <", (c ? i : j) < 0);
			show(c, "int +", (c ? i : j) + 1);
			show(c, "int + wraps", (c ? big : j) + 1);
			show(c, "int *", (c ? i : j) * (c ? big : 2));
			show(c, "int %", (c ? i : j) % 2);
			show(c, "int /", (c ? i : j) / 2);
			show(c, "int <<", (c ? i : j) << 2);
			show(c, "int == float", (c ? i : j) == 3.0);

			// Strings
			show(c, "string <", (c ? "b" : "a") < "b");
			show(c, "string +", (c ? "b" : "a") + (c ? 1 : 2));
			show(c, "string ==", (c ? "x" + i : "y") == "x3");

			// Bools box as Bools
			var boxed:Dynamic = c ? i < j : i > j;
			show(c, "bool boxed", boxed + " " + Type.typeof(boxed));
			var o:Dynamic = {};
			Reflect.setField(o, "flag", c ? i < j : true);
			show(c, "bool field", Reflect.field(o, "flag") + " " + Type.typeof(Reflect.field(o, "flag")));
			var k = j;
			var fromBlocks:Dynamic = c ? {
				k++;
				i < k;
			} : {
				k--;
				i > k;
			};
			show(c, "bool from blocks", fromBlocks + " " + Type.typeof(fromBlocks) + " " + k);
			// A field set by name boxes what it is given by its type
			var byName:Dynamic = {};
			byName.flag = c ? {
				k++;
				i < k;
			} : {
				k--;
				i > k;
			};
			byName.number = c ? {
				k++;
				k;
			} : {
				k--;
				k;
			};
			show(c, "bool from blocks set by name", byName.flag + " " + Type.typeof(byName.flag) + " " + byName.number + " " + Type.typeof(byName.number));
			byName.direct = c ? i < j : i > j;
			byName.int = c ? i : j;
			byName.float = c ? x : y;
			show(c, "set by name", byName.direct + " " + Type.typeof(byName.direct) + " " + byName.int + " " + Type.typeof(byName.int)
				+ " " + byName.float + " " + Type.typeof(byName.float));
			show(c, "bool ==", (c ? i < j : false) == true);

			// Branches of different types
			var intOrFloat:Float = c ? i : x;
			show(c, "int or float", intOrFloat + " " + ((c ? i : x) < 1.0) + " " + ((c ? i : x) + 1));
			var intOrObject:Dynamic = c ? (i : Dynamic) : ("three" : Dynamic);
			show(c, "int or object", intOrObject + " " + Type.typeof(intOrObject));
			var intOrNull:Null<Int> = c ? i : null;
			show(c, "int or null", intOrNull + " " + (intOrNull == null));
			var stringOrNull:String = c ? null : "s";
			show(c, "string or null", stringOrNull + " " + (stringOrNull == null));
			var floatOrBool:Dynamic = c ? (x : Dynamic) : (i < j : Dynamic);
			show(c, "float or bool", floatOrBool + " " + Type.typeof(floatOrBool));

			// Nested, and switches used as values
			show(c, "nested", (c ? (i > 0 ? x : y) : 9.5) < 1.0);
			var key = c ? 1 : 5;
			var sw:Float = switch (key)
			{
				case 0: 0.25;
				case 1: x;
				default: y;
			};
			show(c, "switch float", sw + " " + ((switch (key) { case 1: x; default: y; }) < 0));
			show(c, "switch int", (switch (key) { case 1: i; default: j; }) + 1);
			var switchBool:Dynamic = switch (key)
			{
				case 1: i < j;
				default: i > j;
			};
			show(c, "switch bool", switchBool + " " + Type.typeof(switchBool));
			show(c, "switch mixed", switch (key) { case 1: (i : Dynamic); default: ("five" : Dynamic); });
			var kind = c ? Kind.One : Kind.Two;
			show(c, "switch on an enum", (switch (kind) { case One: x; case Two: y; }) * 2);

			// Statements: an if with no else, and branches of void
			var t = 0;
			if (c)
				t += 1;
			if (c)
				note(t)
			else
				note(-1);
			show(c, "statements", t + " " + noted);
		}
	}
}
