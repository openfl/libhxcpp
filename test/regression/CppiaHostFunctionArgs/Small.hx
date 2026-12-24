function main() {
	final args = Type.resolveClass("hxcpp.FunctionArgs");
	if (args == null)
		Sys.println("no hxcpp.FunctionArgs");
	else {
		final pair:Dynamic = (a:Int, b:Int) -> a + b;
		Sys.println("count " + Reflect.callMethod(args, Reflect.field(args, "count"), [pair]));
	}
}
