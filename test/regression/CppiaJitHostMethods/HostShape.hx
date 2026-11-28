// Host classes that script classes extend
class HostShape {
	public var x(get, set):Float;
	public var name(get, never):String;

	var _x:Float = 0;
	var sets = 0;

	public function new() {}

	function get_x():Float
		return _x;

	function set_x(value:Float):Float {
		sets++;
		return _x = value;
	}

	function get_name():String
		return "shape";

	public function area():Float
		return 1;

	public function scaled(by:Int, extra:Float, label:String, flag:Bool, other:HostShape):String
		return label + ":" + (area() * by + extra) + ":" + flag + ":" + (other == null ? "none" : other.name);

	public function setCount():Int
		return sets;

	public function isBig():Bool
		return area() > 10;

	public function self():HostShape
		return this;
}

// A host subclass that overrides in native code
class HostSquare extends HostShape {
	public var side:Float = 2;

	public function new() {
		super();
	}

	override function get_x():Float
		return _x + 1000;

	override public function area():Float
		return side * side;
}
