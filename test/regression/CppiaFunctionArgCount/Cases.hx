import hxcpp.FunctionArgs;

// The host and the script each compile these types, under names of their own:
// a script class named as a host class would run the host's compiled code.
#if cppia
typedef Run = ScriptRun;
typedef Shape = ScriptShape;
typedef Kind = ScriptKind;
#else
typedef Run = HostRun;
typedef Shape = HostShape;
typedef Kind = HostKind;
#end

interface #if cppia ScriptSized #else HostSized #end
{
	function m3(a:Int, b:Int, c:Int):Int;
}

class #if cppia ScriptShape #else HostShape #end implements #if cppia ScriptSized #else HostSized #end
{
	public function new() {}

	public function m0():Int
		return 0;

	public function m1(a:Int):Int
		return a;

	public function m2(a:Int, b:Int):Int
		return a + b;

	public function m3(a:Int, b:Int, c:Int):Int
		return a + b + c;

	public function m5(a:Int, b:Int, c:Int, d:Int, e:Int):Int
		return a + b + c + d + e;

	public function m6(a:Int, b:Int, c:Int, d:Int, e:Int, f:Int):Int
		return a + b + c + d + e + f;

	public function m7(a:Int, b:Int, c:Int, d:Int, e:Int, f:Int, g:Int):Int
		return a + b + c + d + e + f + g;

	public function optional(a:Int, ?b:Int, c:Int = 3):Int
		return a + c;

	public dynamic function hook(x:Int):Int
		return x;

	public function ownClosure():Dynamic
		return m1;

	public function localUsingThis():Dynamic
		return function(a:Int, b:Int) return m2(a, b) + m0();

	public static function s0():Int
		return 0;

	public static function s2(a:Int, b:Int):Int
		return a + b;

	public static function s6(a:Int, b:Int, c:Int, d:Int, e:Int, f:Int):Int
		return a + b + c + d + e + f;
}

class #if cppia ScriptSubShape #else HostSubShape #end extends #if cppia ScriptShape #else HostShape #end
{
	override public function m2(a:Int, b:Int):Int
		return a * b;
}

// A class of the script's that extends one of the host's, when it runs as a script
class #if cppia ScriptOnHost #else HostOnHost #end extends HostThing
{
	override public function add(a:Int, b:Int):Int
		return a - b;

	public function own():Int
		return 1;
}

enum #if cppia ScriptKind #else HostKind #end
{
	Empty;
	Pair(a:Int, b:Int);
}

class #if cppia ScriptRun #else HostRun #end
{
	static function show(label:String, f:Dynamic):Void
		Sys.println(label + ": " + FunctionArgs.count(f));

	public static function run():Void
	{
		var shape = new Shape();
		show("method 0", shape.m0);
		show("method 1", shape.m1);
		show("method 2", shape.m2);
		show("method 5", shape.m5);
		show("method 6", shape.m6);
		show("method 7", shape.m7);
		show("method with optional arguments", shape.optional);
		show("method closed over inside its class", shape.ownClosure());
		show("local function using this", shape.localUsingThis());
		var sized:#if cppia ScriptSized #else HostSized #end = shape;
		show("method of an interface", sized.m3);
		var sub = new #if cppia ScriptSubShape #else HostSubShape #end();
		show("overriding method", sub.m2);
		show("inherited method", sub.m5);
		show("dynamic method", shape.hook);
		shape.hook = function(x:Int) return x + 1;
		show("dynamic method set", shape.hook);

		show("static 0", Shape.s0);
		show("static 2", Shape.s2);
		show("static 6", Shape.s6);

		var captured = 4;
		show("local 0", function() return 1);
		show("local 1 capturing", function(a:Int) return a + captured);
		show("local 5", function(a:Int, b:Int, c:Int, d:Int, e:Int) return a);
		show("local 6", function(a:Int, b:Int, c:Int, d:Int, e:Int, f:Int) return a);
		show("local 7", function(a:Int, b:Int, c:Int, d:Int, e:Int, f:Int, g:Int) return a);
		function named(a:Int, b:Int, c:Int)
			return a + b + c + captured;
		show("named local 3", named);
		show("local with optional arguments", function(a:Int, ?b:Int, c:Int = 3) return a);
		show("arrow 1", (x:Int) -> x);
		var typed:Int->Int->Int = shape.m2;
		show("typed variable", typed);
		show("bound first", shape.m2.bind(1));
		show("bound second", shape.m2.bind(_, 2));
		show("bound all", Shape.s2.bind(1, 2));

		show("Reflect.field method 2", Reflect.field(shape, "m2"));
		show("Reflect.field method 7", Reflect.field(shape, "m7"));
		show("Reflect.field static 2", Reflect.field(Type.getClass(shape), "s2"));
		var holder = {f: function(a:Int, b:Int, c:Int) return a};
		show("Reflect.field object's function", Reflect.field(holder, "f"));
		show("Reflect.getProperty method 1", Reflect.getProperty(shape, "m1"));

		show("enum constructor 2", Kind.Pair);
		show("enum constructor 0", Kind.Empty);

		var host = new HostThing();
		Sys.println("host class from: " + host.where());
		show("host method 2", host.add);
		show("host static 1", HostThing.twice);
		show("Reflect.field host method 2", Reflect.field(host, "add"));
		var onHost = new #if cppia ScriptOnHost #else HostOnHost #end();
		show("override of a host method", onHost.add);
		show("host method inherited", onHost.scale);
		show("own method of a host subclass", onHost.own);
		show("Std.string", Std.string);
		show("Math.max", Math.max);
		show("String method 1", "abc".charAt);
		show("Array method 1", [1, 2].push);

		show("Reflect.makeVarArgs", Reflect.makeVarArgs(function(args:Array<Dynamic>) return args.length));
		show("null", null);
		show("Int", 3);
		show("Float", 2.5);
		show("Bool", true);
		show("String", "f");
		show("object", {a: 1});
		show("array", [1, 2]);
		show("class", Type.getClass(shape));
		show("enum value", Kind.Pair(1, 2));
		show("instance", shape);

		// Reading the count changes nothing about a call
		var f:Dynamic = shape.m2;
		FunctionArgs.count(f);
		Sys.println("call after count: " + f(3, 4));
	}
}
