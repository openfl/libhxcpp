package;

/**
	An abstract over a host type, as openfl.Vector is: its methods are static
	functions of a private implementation class, for which the host gives a
	script no binding, so a script calls them by name.
**/
abstract HostVector(Array<Float>) {
	public var length(get, never):Int;

	public function new(count:Int) {
		this = [for (i in 0...count) 0.0];
	}

	function get_length():Int
		return this.length;

	@:arrayAccess public function get(index:Int):Float
		return this[index];

	@:arrayAccess public function set(index:Int, value:Float):Float
		return this[index] = value;
}
