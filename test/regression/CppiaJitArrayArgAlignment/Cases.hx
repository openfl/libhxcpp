// The host and the script each compile this class, under names of their own:
// a script class named as a host class would run the host's compiled code.
#if cppia
typedef Run = ScriptRun;
#else
typedef Run = HostRun;
#end

class #if cppia ScriptRun #else HostRun #end {
	// A call's result, which waits in a temporary while the right of its + runs
	static function held(i:Int):Int
		return i;

	static function strings(one:Int, b:String, c:String, x:String) {
		var a = ["a", b, c, b];
		Sys.println("String indexOf: " + (held(one) + a.indexOf(b) == 2 && held(one) + a.indexOf(x) == 0));
		Sys.println("String lastIndexOf: " + (held(one) + a.lastIndexOf(b) == 4 && held(one) + a.lastIndexOf(x) == 0));
		Sys.println("String contains: " + (held(one) + (a.contains(c) ? 1 : 0) == 2 && held(one) + (a.contains(x) ? 1 : 0) == 1));
		Sys.println("String remove: " + (held(one) + (a.remove(b) ? 1 : 0) == 2 && held(one) + (a.remove(x) ? 1 : 0) == 1 && a.join(",") == "a,c,b"));
		a.unshift(x);
		Sys.println("String unshift: " + (a.join(",") == "x,a,c,b"));
		a.insert(one, b);
		a.insert(one + 1, c);
		Sys.println("String insert: " + (a.join(",") == "x,b,c,a,c,b"));
	}

	static function floats(one:Int, b:Float, c:Float, x:Float) {
		var a = [0.5, b, c, b];
		Sys.println("Float indexOf: " + (held(one) + a.indexOf(b) == 2 && held(one) + a.indexOf(x) == 0));
		Sys.println("Float lastIndexOf: " + (held(one) + a.lastIndexOf(b) == 4 && held(one) + a.lastIndexOf(x) == 0));
		Sys.println("Float contains: " + (held(one) + (a.contains(c) ? 1 : 0) == 2 && held(one) + (a.contains(x) ? 1 : 0) == 1));
		Sys.println("Float remove: " + (held(one) + (a.remove(b) ? 1 : 0) == 2 && held(one) + (a.remove(x) ? 1 : 0) == 1 && a.join(",") == "0.5,2.5,1.5"));
		a.unshift(x);
		Sys.println("Float unshift: " + (a.join(",") == "9.5,0.5,2.5,1.5"));
		a.insert(one, b);
		a.insert(one + 1, c);
		Sys.println("Float insert: " + (a.join(",") == "9.5,1.5,2.5,0.5,2.5,1.5"));
	}

	public static function run() {
		strings(1, "b", "c", "x");
		floats(1, 1.5, 2.5, 9.5);
	}
}
