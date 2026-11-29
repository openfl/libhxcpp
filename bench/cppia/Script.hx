package;

/** These classes are compiled only to CPPIA, never into the native host. **/
class Script {
	static function main() {
		CppiaBridge.workload = switch (CppiaBridge.name) {
			case "int_loop": new IntLoop();
			case "float_array": new FloatArray();
			case "alloc_objects": new AllocObjects();
			case "virtual_call": new VirtualCall();
			case "closure_call": new ClosureCall();
			case "native_call": new NativeCall();
			case "native_callback": new NativeCallback();
			case "bunny_update": new BunnyUpdate();
			case "openfl_frame": new OpenflFrame();
			case "call_by_name": new CallByName();
			case "host_sort": new HostSort();
			case "host_statics": new HostStatics();
			case "closure_expr": new ClosureExpr();
			case "script_map": new ScriptMap();
			default: throw 'Unknown CPPIA workload ${CppiaBridge.name}';
		};
	}
}

class IntLoop implements CppiaWorkload {
	public function new() {}

	public function run():Int {
		var value = 17;
		var sum = 0;
		for (i in 0...500000) {
			value = (value * 13 + i) & 65535;
			if ((value & 1) == 0)
				sum ^= value;
			else
				sum ^= value << 1;
		}
		return sum;
	}
}

class FloatArray implements CppiaWorkload {
	public function new() {}

	public function run():Int {
		var values = [for (i in 0...512) i * 0.5];
		var sum = 0;
		for (i in 0...200000) {
			var slot = i & 511;
			var value = values[slot] * 0.5 + (i & 255) * 0.25;
			values[slot] = value;
			sum += Std.int(value * 16);
		}
		return sum;
	}
}

class ScriptObject {
	public var value:Int;
	public var next:ScriptObject;

	public function new(value:Int, next:ScriptObject) {
		this.value = value;
		this.next = next;
	}
}

class AllocObjects implements CppiaWorkload {
	public function new() {}

	public function run():Int {
		var live:Array<ScriptObject> = [];
		live.resize(1024);
		var sum = 0;
		for (i in 0...100000) {
			var slot = i & 1023;
			// Keep a bounded live graph as well as short-lived script instances.
			var obj = new ScriptObject(i, live[slot] == null ? null : live[slot].next);
			if ((i & 3) == 0)
				obj.next = new ScriptObject(i ^ 0x1234, null);
			live[slot] = obj;
			sum += obj.value & 1023;
		}
		for (obj in live) {
			sum += obj.value;
			if (obj.next != null)
				sum += obj.next.value;
		}
		return sum;
	}
}

class ScriptOperation {
	public function new() {}
	public function apply(value:Int):Int {
		return value + 3;
	}
}

class OtherOperation extends ScriptOperation {
	override public function apply(value:Int):Int {
		return value ^ 0x1357;
	}
}

class VirtualCall implements CppiaWorkload {
	final operations:Array<ScriptOperation> = [new ScriptOperation(), new OtherOperation()];
	public function new() {}

	public function run():Int {
		var sum = 0;
		for (i in 0...200000)
			sum += operations[i & 1].apply(i & 1023);
		return sum;
	}
}

class ClosureCall implements CppiaWorkload {
	public function new() {}

	public function run():Int {
		var bias = 7;
		var callback = function(value:Int):Int {
			bias = (bias + 3) & 1023;
			return (value & 1023) + bias;
		};
		var sum = 0;
		for (i in 0...200000)
			sum += callback(i);
		return sum;
	}
}

class NativeCall implements CppiaWorkload {
	public function new() {}

	public function run():Int {
		var sum = 0;
		for (i in 0...200000)
			sum += CppiaBridge.step(i & 1023);
		return sum;
	}
}

class NativeCallback implements CppiaWorkload {
	public function new() {}

	public function run():Int {
		var bias = 7;
		return CppiaBridge.repeat(200000, function(value:Int):Int {
			bias = (bias + 3) & 1023;
			return (value & 1023) + bias;
		});
	}
}

// Shaped like the update loop of OpenFL's BunnyMark: script objects that extend
// a host display object, moved through its Float properties, read from an
// array, by a listener the host calls once a frame
class Bunny extends HostSprite {
	public var speedX:Float = 0;
	public var speedY:Float = 0;

	public function new() {
		super();
	}
}

class BunnyUpdate implements CppiaWorkload {
	static inline var COUNT = 2000;
	static inline var FRAMES = 10;
	static inline var GRAVITY = 0.5;
	static inline var MAX_X = 800.0;
	static inline var MAX_Y = 600.0;

	final bunnies:Array<Bunny> = [];
	var seed = 1;

	public function new() {
		for (i in 0...COUNT)
			bunnies.push(new Bunny());
	}

	// The same numbers each run, interpreted or jitted, where Math.random would not be
	function random():Float {
		seed = (seed * 1103515245 + 12345) & 0x7fffffff;
		return seed / 2147483647.0;
	}

	function onFrame(frame:Int):Void {
		for (bunny in bunnies) {
			bunny.x += bunny.speedX;
			bunny.y += bunny.speedY;
			bunny.speedY += GRAVITY;
			if (bunny.x > MAX_X) {
				bunny.speedX *= -1;
				bunny.x = MAX_X;
			} else if (bunny.x < 0) {
				bunny.speedX *= -1;
				bunny.x = 0;
			}
			if (bunny.y > MAX_Y) {
				bunny.speedY *= -0.8;
				bunny.y = MAX_Y;
				if (random() > 0.5)
					bunny.speedY -= 3 + random() * 4;
			} else if (bunny.y < 0) {
				bunny.speedY = 0;
				bunny.y = 0;
			}
		}
	}

	public function run():Int {
		seed = 1;
		for (bunny in bunnies) {
			bunny.x = random() * MAX_X;
			bunny.y = random() * MAX_Y;
			bunny.speedX = random() * 5;
			bunny.speedY = random() * 5 - 2.5;
			bunny.changes = 0;
		}
		CppiaBridge.frames(FRAMES, onFrame);
		var sum = 0;
		for (bunny in bunnies)
			sum += Std.int(bunny.x) + Std.int(bunny.y) * 3 + bunny.changes;
		return sum;
	}
}

// Shaped like an OpenFL application's frame: a scene of script display objects
// that extend the host's, moved by a listener the host calls on ENTER_FRAME,
// one in ten with a listener of its own given as a closure, each update making a
// small object as a Point would, the dead replaced, and the host rendering the
// scene by reading every transform
class Particle extends HostDisplayObject {
	public var vx:Float = 0;
	public var vy:Float = 0;
	public var life:Int = 0;

	public function new() {
		super();
	}
}

class Step {
	public var dx:Float;
	public var dy:Float;

	public function new(dx:Float, dy:Float) {
		this.dx = dx;
		this.dy = dy;
	}
}

class Scene extends HostContainer {
	public function new() {
		super();
	}
}

class OpenflFrame implements CppiaWorkload {
	static inline var COUNT = 1000;
	static inline var FRAMES = 10;

	var seed = 1;
	var spawned = 0;
	var spins = 0;
	var scene:Scene;
	var particles:Array<Particle>;

	public function new() {}

	function random():Float {
		seed = (seed * 1103515245 + 12345) & 0x7fffffff;
		return seed / 2147483647.0;
	}

	function spawn():Particle {
		var p = new Particle();
		p.x = random() * 800;
		p.y = random() * 600;
		p.vx = random() * 4 - 2;
		p.vy = random() * 4 - 2;
		p.life = 3 + Std.int(random() * 80);
		if (spawned++ % 10 == 0)
			p.addEventListener("enterFrame", e -> {
				p.rotation += 3;
				spins++;
			});
		scene.addChild(p);
		return p;
	}

	function onEnterFrame(e:HostEvent):Void {
		for (i in 0...particles.length) {
			var p = particles[i];
			var step = new Step(p.vx, p.vy + 0.1);
			p.x += step.dx;
			p.y += step.dy;
			p.vy = step.dy;
			p.alpha = p.life / 80;
			if (--p.life <= 0) {
				scene.removeChild(p);
				particles[i] = spawn();
			}
		}
	}

	public function run():Int {
		seed = 1;
		spawned = 0;
		spins = 0;
		scene = new Scene();
		particles = [];
		scene.addEventListener("enterFrame", onEnterFrame);
		for (i in 0...COUNT)
			particles.push(spawn());
		return HostContainer.runFrames(scene, FRAMES) + spins * 1000 + scene.numChildren;
	}
}

// Calls a script makes by name: an abstract over a host type whose methods
// the host gives no binding for, as openfl.Vector's are
class CallByName implements CppiaWorkload {
	final values = CppiaBridge.vector(1000);

	public function new() {}

	public function run():Int {
		var sum = 0;
		for (i in 0...100000) {
			var slot = i % values.length;
			values[slot] = values[slot] * 0.5 + (i & 255);
			sum += Std.int(values[slot]);
		}
		return sum;
	}
}

// Array.sort, which is host code, sorting a script's Ints with a comparator the
// script gives it, as a game sorts its own values by a key
class HostSort implements CppiaWorkload {
	final values:Array<Int>;

	public function new() {
		var seed = 1;
		values = [
			for (i in 0...1000) {
				seed = (seed * 1103515245 + 12345) & 0x7fffffff;
				seed % 100000;
			}
		];
	}

	public function run():Int {
		var sum = 0;
		for (r in 0...10) {
			var sorted = values.copy();
			sorted.sort(function(a:Int, b:Int):Int return a - b);
			sum = (sum * 31 + sorted[r * 97]) | 0;
		}
		return sum;
	}
}

class HostStatics implements CppiaWorkload {
	public function new() {}

	public function run():Int {
		var sum = 0;
		for (i in 0...200000) {
			// A read and a write of host static objects each pass
			var values = CppiaBridge.values;
			sum += values[i & 15];
			CppiaBridge.last = values;
		}
		return sum;
	}
}

// A closure whose result is an operand of an operator, as fib(n - 1) + fib(n - 2)
// is: a call's result has no type of its own, so the operator takes it as a Dynamic
class ClosureExpr implements CppiaWorkload {
	public function new() {}

	public function run():Int {
		var scale = 3;
		var f = function(x:Int):Int return (x * scale) & 4095;
		var sum = 0;
		for (i in 0...200000)
			sum = (sum + f(i) % 1000) & 0xffffff;
		return sum;
	}
}

// Array.map and filter on a script's Ints, which Haxe inlines into the script as
// loops calling the closures
class ScriptMap implements CppiaWorkload {
	final values = [for (i in 0...1000) i];

	public function new() {}

	public function run():Int {
		var sum = 0;
		for (r in 0...10) {
			var doubled = values.map(x -> x * 2 + r);
			var odd = values.filter(x -> (x + r) & 1 == 1);
			sum = (sum * 31 + doubled[r * 97] + odd.length) | 0;
		}
		return sum;
	}
}
