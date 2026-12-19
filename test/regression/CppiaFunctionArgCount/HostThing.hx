// A class of the host's that the script uses: its methods are compiled code
// whichever side asks
class HostThing {
	public function new() {}

	public function add(a:Int, b:Int):Int
		return a + b;

	public function scale(x:Int):Int
		return x * 2;

	public static function twice(x:Int):Int
		return x * 2;

	// Says whether the script reached the host's class or a copy of its own
	public function where():String
		return #if cppia "script" #else "host" #end;
}
