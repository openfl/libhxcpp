// A host subclass whose overrides are C++ ones
class HostCalcChild extends HostCalc {
	public function new() {
		super();
	}

	override public function addInt(a:Int):Int
		return a + 1000;

	override public function half(x:Float):Float
		return x / 4;

	override function get_prop():Float
		return value + 0.5;
}
