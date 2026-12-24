// The host and the script each compile these types, under names of their own:
// a script class named as a host class would run the host's compiled code.
#if cppia
typedef Run = ScriptRun;
typedef Shape = ScriptShape;
typedef Round = ScriptRound;
typedef Sized = ScriptSized;
#else
typedef Run = HostRun;
typedef Shape = HostShape;
typedef Round = HostRound;
typedef Sized = HostSized;
#end

interface #if cppia ScriptSized #else HostSized #end
{
	function size(x:Int):Int;
}

class #if cppia ScriptShape #else HostShape #end implements Sized
{
	public var scale:Int;

	public function new(scale:Int)
		this.scale = scale;

	public function size(x:Int):Int
		return x * scale;

	public function other(x:Int):Int
		return x + scale;

	public dynamic function hook(x:Int):Int
		return x;

	public static function twice(x:Int):Int
		return x * 2;

	public static function thrice(x:Int):Int
		return x * 3;

	// Captures this and nothing else
	public function usingThis():Int->Int
		return function(x:Int):Int return x + scale;

	// Captures this and a value of its own
	public function adding(n:Int):Int->Int
		return function(x:Int):Int return x + scale + n;

	public function ownSize():Int->Int
		return size;
}

class #if cppia ScriptRound #else HostRound #end extends Shape
{
	override public function size(x:Int):Int
		return x * scale * 3;
}

class #if cppia ScriptRun #else HostRun #end
{
	static function adder(n:Int):Int->Int
		return function(x:Int):Int return x + n;

	static function namer(s:String, f:Float):Int->String
		return function(x:Int):String return s + x + f;

	static function plain():Int->Int
		return function(x:Int):Int return x + 1;

	// Compared as the types they have, as Dynamics, by Reflect and by an Array
	static function compare(what:String, a:Int->Int, b:Int->Int):Void
	{
		var da:Dynamic = a, db:Dynamic = b;
		Sys.println('$what: ${a == b} ${a != b} ${da == db} ${da != db} ${Reflect.compareMethods(a, b)} ${[a].indexOf(b)} ${[a].contains(b)} ${[da].indexOf(db)} ${[a].remove(b)}');
	}

	static function locals():Void
	{
		var one = adder(1), two = adder(2);
		compare("other value captured", one, two);
		compare("same value captured", one, adder(1));
		compare("itself", one, one);
		var held = {f: one};
		var kept:Dynamic = [one, two];
		compare("itself, from a field", one, held.f);
		compare("itself, from an array", two, kept[1]);
		compare("nothing captured", plain(), plain());
		var a = namer("a", 0.5), b = namer("b", 0.5);
		Sys.println('strings and floats captured: ${a == b} ${a == a}');

		var made = [for (i in 0...3) function(x:Int):Int return x * i];
		Sys.println('made in a loop: ${made[0] == made[1]} ${made[1] == made[1]} ${made.indexOf(made[2])}');

		function count(n:Int):Int
			return n == 0 ? 0 : 1 + count(n - 1);
		var again:Int->Int = count;
		compare("named, itself", count, again);

		var seen:Int->Int = null;
		function looksAtItself(x:Int):Int
		{
			seen = looksAtItself;
			return x;
		}
		looksAtItself(1);
		compare("named, seen from inside", looksAtItself, seen);
		Sys.println('against null: ${one == null} ${null == one} ${Reflect.compareMethods(one, null)}');
		Sys.println('against another kind: ${(one : Dynamic) == "one"} ${(one : Dynamic) == 1} ${Reflect.compareMethods(one, Shape.twice)}');
	}

	static function insideMethods():Void
	{
		var s = new Shape(2), t = new Shape(3);
		var kept = s.usingThis();
		compare("this captured, made twice", kept, s.usingThis());
		compare("this captured, itself", kept, kept);
		compare("this and a value captured", s.adding(1), s.adding(2));
		compare("this of another object", s.usingThis(), t.usingThis());
	}

	static function methods():Void
	{
		var s = new Shape(2), t = new Shape(2), r = new Round(2);
		var asSized:Sized = s, asShape:Shape = r, untyped_:Dynamic = s;
		compare("method", s.size, s.size);
		compare("method of another object", s.size, t.size);
		compare("other method", s.size, s.other);
		compare("method taken inside its class", s.size, s.ownSize());
		compare("method by its interface, twice", asSized.size, asSized.size);
		compare("method read by name", s.size, Reflect.field(s, "size"));
		compare("method read from a Dynamic", s.other, untyped_.other);
		compare("overriding method", r.size, asShape.size);
		compare("inherited method", r.other, asShape.other);
		compare("method and a local function", s.size, s.usingThis());
		compare("static", Shape.twice, Shape.twice);
		compare("other static", Shape.twice, Shape.thrice);
		compare("static read by name", Shape.twice, Reflect.field(Shape, "twice"));
		compare("dynamic method", s.hook, s.hook);
		compare("dynamic method of another object", s.hook, t.hook);
		s.hook = adder(1);
		t.hook = adder(2);
		compare("dynamic method set", s.hook, t.hook);
		compare("dynamic method set, itself", s.hook, s.hook);
	}

	static function listeners():Void
	{
		var list = new HostListeners();
		Sys.println("listeners of the " + list.where());
		var one = adder(1), two = adder(2), s = new Shape(5);
		list.add(one);
		list.add(two);
		list.add(two);
		list.add(s.size);
		list.add(s.size);
		Sys.println("added: " + list.call(10));
		Sys.println("one like the first removed: " + list.remove(adder(1)) + " " + list.call(10));
		Sys.println("the second removed: " + list.remove(two) + " " + list.call(10));
		Sys.println("the method removed: " + list.remove(s.size) + " " + list.call(10));
		Sys.println("the first removed: " + list.remove(one) + " " + list.call(10));
	}

	public static function run():Void
	{
		locals();
		insideMethods();
		methods();
		listeners();
	}
}
