// A list of listeners the host keeps, as an event dispatcher does: whichever side
// asks, compiled code looks for the function
class HostListeners {
	final list:Array<Int->Int> = [];

	public function new() {}

	public function add(f:Int->Int):Void {
		if (list.indexOf(f) < 0)
			list.push(f);
	}

	public function remove(f:Int->Int):Bool
		return list.remove(f);

	public function call(x:Int):String
		return [for (f in list) f(x)].join(",");

	// Says whether the script reached the host's class or a copy of its own
	public function where():String
		return #if cppia "script" #else "host" #end;
}
