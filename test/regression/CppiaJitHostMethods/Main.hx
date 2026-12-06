import HostShape;

// Under the JIT, a call of a host method on a script class that extends the
// host class calls the host method directly when the object is of that host
// class and no script class overrides the method, skipping the check the
// host class makes for an override. Overrides in script, inherited ones and a
// host subclass's own still run. The same cases run as compiled code, then as
// a script with the JIT off and on, and print the same lines each time.
function main() {
	Sys.println("-- compiled");
	Compiled.run();
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [false, true]) {
		Sys.println(jit ? "-- script, JIT on" : "-- script, JIT off");
		cpp.cppia.Host.enableJit(jit);
		try {
			cpp.cppia.Host.runFile(script);
		} catch (e:Dynamic) {
			Sys.println("error: " + e);
		}
	}
}

// The same cases as Script.hx, compiled into the host

class CompiledPlain extends HostShape {
	public function new() {
		super();
	}
}

class CompiledCircle extends HostShape {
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

class CompiledSmallCircle extends CompiledCircle {
	public function new() {
		super(1);
	}
}

class CompiledRing extends CompiledCircle {
	public function new() {
		super(2);
	}

	override public function area():Float
		return super.area() - 1;
}

class CompiledFancySquare extends HostSquare {
	public function new() {
		super();
	}
}

class CompiledOwnX extends HostShape {
	public function new() {
		super();
	}

	override function get_x():Float
		return -1;
}

class Compiled {
	static function describe(label:String, s:HostShape):String {
		return '$label x=${s.x} name=${s.name} area=${s.area()} big=${s.isBig()} sets=${s.setCount()} '
			+ s.scaled(2, 0.5, label, true, s.self());
	}

	public static function run() {
		var plain = new CompiledPlain();
		var circle = new CompiledCircle(2);
		var small = new CompiledSmallCircle();
		var ring = new CompiledRing();
		var fancy = new CompiledFancySquare();
		var own = new CompiledOwnX();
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
