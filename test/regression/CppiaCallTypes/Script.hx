// The cases CppiaCallTypes runs typed and untyped: each closure is called once,
// as an operand, where the type of the call's result decides what the operator
// does. The calls are the module's only CALLs, in this order, which Main.hx's
// SCRIPT_CALLS lists: a Float, an Int and a Bool result in turn, so that types
// applied one call out of place would change what is printed. Every value is
// exact, so compiled code and cppia print the same.
class Script {
	static function main() {
		var k = 3;
		var n_i:Void->Int = () -> k * 5;
		var i_i:Int->Int = x -> x * k + 1;
		var f_i:Float->Int = x -> Std.int(x * 4);
		var b_i:Bool->Int = b -> b ? k : -k;
		var if_i:(Int, Float) -> Int = (a, x) -> a + Std.int(x);
		var ifb_i:(Int, Float, Bool) -> Int = (a, x, b) -> b ? a + Std.int(x * 2) : a;
		var n_f:Void->Float = () -> k * 0.5;
		var i_f:Int->Float = x -> x * 0.25;
		var f_f:Float->Float = x -> x * 0.5 + 0.25;
		var b_f:Bool->Float = b -> b ? 0.75 : -0.75;
		var fb_f:(Float, Bool) -> Float = (x, b) -> b ? x * 2 : x;
		var n_b:Void->Bool = () -> k > 2;
		var i_b:Int->Bool = x -> x > k;
		var f_b:Float->Bool = x -> x < 1.5;
		var b_b:Bool->Bool = b -> !b;
		var bi_b:(Bool, Int) -> Bool = (b, x) -> b && x > k;
		var i_s:Int->String = x -> x > 0 ? "s" + x : null;

		Sys.println("Void->Float " + n_f() * 0.5);
		Sys.println("Void->Int " + (n_i() + 1));
		Sys.println("Void->Bool " + !n_b());
		Sys.println("Int->Float " + (i_f(7) + 0.25));
		Sys.println("Int->Int " + i_i(4) * 2);
		Sys.println("Int->Bool " + (i_b(5) && true));
		Sys.println("Float->Float " + f_f(2.5) / 2);
		Sys.println("Float->Int " + (f_i(1.75) - 1));
		Sys.println("Float->Bool " + (f_b(1.0) ? 1 : 0));
		Sys.println("Bool->Float " + b_f(true) * 4);
		Sys.println("Bool->Int " + (b_i(false) + 10));
		Sys.println("Bool->Bool " + (b_b(false) == true));
		Sys.println("(Float, Bool)->Float " + (fb_f(0.75, true) + 1));
		Sys.println("(Int, Float)->Int " + if_i(3, 2.5) * 3);
		Sys.println("(Bool, Int)->Bool " + (bi_b(true, 4) ? "yes" : "no"));
		Sys.println("(Int, Float, Bool)->Int " + (ifb_i(2, 1.5, true) % 4));
		Sys.println("Int->String " + (i_s(3) + "!"));
		Sys.println("Int->String null " + (i_s(-1) + "!"));
	}
}
