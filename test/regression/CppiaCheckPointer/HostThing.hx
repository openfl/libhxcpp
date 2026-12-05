// A class and an enum of the host: Main names them, so that the host has them
// and the script uses the host's own
class HostThing {
	public var value:Int = 7;

	public function new() {}

	public function method():Int {
		return value + 1;
	}
}

enum HostKind {
	Solo;
	Pair(n:Int);
}
