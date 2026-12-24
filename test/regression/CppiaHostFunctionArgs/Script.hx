class Script {
	var scale = 2;

	function new() {}

	function pair(a:Int, b:Int):Int
		return (a + b) * scale;

	static function none():Int
		return 0;

	static function main() {
		// Named as a String only: a host without the class still loads this script
		final args = Type.resolveClass("hxcpp.FunctionArgs");
		if (args == null) {
			Sys.println("the host has no hxcpp.FunctionArgs");
			return;
		}
		final count:Dynamic = Reflect.field(args, "count");
		final captured = 3;
		final local = function(a:Int, b:Int, c:Int):Int return a + b + c + captured;
		final all:Array<Dynamic> = [none, new Script().pair, local, Reflect.makeVarArgs(given -> given.length), "text", null];
		Sys.println("counts: " + [for (f in all) (Reflect.callMethod(args, count, [f]) : Int)].join(" "));
	}
}
