// Closures that give something other than their type says, which only an unsafe
// cast allows. A typed call's result is converted to the call's type, as
// generated C++ converts a Dynamic to the type it is assigned to: Main.hx's
// compiled cases do that conversion with typed variables. The calls are the
// module's only CALLs, in this order, which Main.hx's UNSAFE_CALLS lists.
class Unsafe {
	static function main() {
		var half:Void->Int = cast (() -> 2.5);
		var five:Void->Bool = cast (() -> 5);
		var whole:Void->Float = cast (() -> 3);
		var number:Void->String = cast (() -> 42);
		var takesFloat:Int->Int = cast ((x:Float) -> x * 0.5);
		var none:Void->Int = cast (() -> null);

		Sys.println("Float as Int, + " + (half() + 1));
		Sys.println("Float as Int, * " + half() * 4);
		Sys.println("Float as Int, % " + half() % 2);
		Sys.println("Float as Int, < " + (half() < 2.25));
		Sys.println("Int as Bool, == " + (five() == true));
		Sys.println("Int as Bool, ?: " + (five() ? "yes" : "no"));
		Sys.println("Int as Float " + whole() * 0.5);
		Sys.println("Int as String " + (number() + "!"));
		Sys.println("Float argument and result as Int " + (takesFloat(3) + 1));
		Sys.println("null as Int " + (none() + 1));
		Sys.println("Float as Int, / " + half() / 2);
		Sys.println("Float as Int, as a String " + half());
		Sys.println("Int as Bool, as a String " + five());
	}
}
