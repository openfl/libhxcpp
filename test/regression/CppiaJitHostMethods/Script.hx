// The same cases as Compiled in Main.hx, run as a script
import HostShape;

class Plain extends HostShape {
	public function new() {
		super();
	}
}

class Circle extends HostShape {
	public var radius:Float;

	public function new(radius:Float) {
		super();
		this.radius = radius;
	}

	override public function area():Float
		return 3 * radius * radius;

	override function get_name():String
		return "circle";
}

class SmallCircle extends Circle {
	public function new() {
		super(1);
	}
}

class Ring extends Circle {
	public function new() {
		super(2);
	}

	override public function area():Float
		return super.area() - 1;
}

class FancySquare extends HostSquare {
	public function new() {
		super();
	}
}

class OwnX extends HostShape {
	public function new() {
		super();
	}

	override function get_x():Float
		return -1;
}

class Script {
	static function describe(label:String, s:HostShape):String {
		return '$label x=${s.x} name=${s.name} area=${s.area()} big=${s.isBig()} sets=${s.setCount()} '
			+ s.scaled(2, 0.5, label, true, s.self());
	}

	static function main() {
		var plain = new Plain();
		var circle = new Circle(2);
		var small = new SmallCircle();
		var ring = new Ring();
		var fancy = new FancySquare();
		var own = new OwnX();
		var host = new HostShape();
		var square = new HostSquare();

		// Calls through each script class's own type
		var total = 0.0;
		for (i in 0...100) {
			plain.x += 1.5;
			circle.x = circle.x + i;
			small.x += plain.x;
			ring.x = i;
			fancy.x += 2;
			own.x += 1;
			total += plain.area() + circle.area() + small.area() + ring.area() + fancy.area() + own.area();
		}
		Sys.println('loop $total');
		Sys.println(describe("plain", plain));
		Sys.println(describe("circle", circle));
		Sys.println(describe("small", small));
		Sys.println(describe("ring", ring));
		Sys.println(describe("fancy", fancy));
		Sys.println(describe("own", own));
		Sys.println(describe("host", host));
		Sys.println(describe("square", square));
		Sys.println('typed ${plain.x} ${plain.name} ${plain.isBig()} ${small.name} ${small.area()} ${fancy.x} ${fancy.area()} ${own.x} ${ring.area()}');

		// One call site, objects of every class
		var all:Array<HostShape> = [plain, circle, small, ring, fancy, own, host, square];
		var names = [for (s in all) s.name + "/" + s.area() + "/" + s.x];
		Sys.println('mixed $names');
	}
}
