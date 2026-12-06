// Under the JIT, a call through a local declared with a function literal that
// nothing writes again calls the literal's code directly: none of the checks of
// what the local holds, and its captured variables copied by moves known when
// the caller compiles. Each captured variable size and result kind, a result
// wanted as a Dynamic, and the calls that must go the general way: a local
// written again later, in a loop or in a branch, one a closure writes, null or
// maybe null, passed out and called elsewhere, given fewer arguments than the
// literal takes; and a closure's copy of a known local, literals made in a loop,
// a throw and recursion.
// The same cases run compiled into the host, then as a script with the JIT off
// and on, and print the same lines each time.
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
class Compiled {
	static function callIt(f:Int->Int, x:Int):Int
		return f(x);

	static function makeAdder(k:Int):Int->Int {
		var add = (x:Int) -> x + k;
		return add;
	}

	static function recurse(n:Int):Int {
		var step = (x:Int) -> x + 1;
		return n == 0 ? 0 : step(recurse(n - 1));
	}

	public static function run() {
		// Locals declared with a function literal and never written again, with
		//  captured variables of each size
		var i = 3;
		var fl = 0.25;
		var s = "s";
		var b = true;
		var o = [4, 5];
		var all = (x:Int) -> x * i + Std.int(fl * 4) + s.length + (b ? 1 : 0) + o[1];
		var sum = 0;
		for (k in 0...1000)
			sum += all(k);
		Sys.println("known " + sum + " " + all(-7));

		// Each result kind, a result wanted as a Dynamic, and no result
		var asFloat = (x:Int) -> x * fl;
		var asString = (x:Int) -> s + x;
		var asBool = (x:Int) -> x > i;
		var asObject = (x:Int) -> [x, i];
		var acc = [];
		var nothing = (x:Int) -> {
			acc.push(x);
		};
		nothing(1);
		nothing(2);
		var dyn:Dynamic = all(2);
		var mixed = 0;
		// Haxe's C++ for a local function's result % 7 is a Float, so here it is an Int first
		for (k in 0...100) {
			var r:Int = all(k);
			mixed = (mixed + r % 7) & 0xffff;
		}
		Sys.println("kinds " + asFloat(3) + " " + asString(4) + " " + asBool(5) + " " + asBool(1) + " " + asObject(6) + " " + acc + " " + dyn
			+ " " + mixed);

		// Written again later, in a loop and in a branch
		var later = (x:Int) -> x + 1;
		var before = later(1);
		later = (x:Int) -> x + 100;
		var looped = (x:Int) -> x;
		var seen = [];
		for (k in 0...4) {
			seen.push(looped(k));
			if (k == 1)
				looped = (x:Int) -> -x;
		}
		var branched = (x:Int) -> x * 2;
		if (seen.length > 3)
			branched = (x:Int) -> x * 3;
		Sys.println("written " + before + " " + later(1) + " loop " + seen + " branch " + branched(5));

		// Captured and written by another closure, and captured then written by
		//  its own function
		var shared = (x:Int) -> x + 1;
		var replace = () -> {
			shared = (x:Int) -> x + 1000;
		};
		var first = shared(1);
		replace();
		var changed = (x:Int) -> x * 2;
		var callsChanged = () -> changed(4);
		var beforeChange = callsChanged();
		changed = (x:Int) -> x * 5;
		Sys.println("written by closures " + first + " " + shared(1) + " " + beforeChange + " " + callsChanged() + " " + changed(1));

		// Null, and a value that may be null
		var none:Int->Int = null;
		var maybe = seen.length > 10 ? (x:Int) -> x : null;
		Sys.println("null " + (try Std.string(none(1)) catch (e:Dynamic) "throws") + " " + (try Std.string(maybe(1)) catch (e:Dynamic) "throws"));

		// Passed out, stored and returned, and called elsewhere
		var passed = (x:Int) -> x * i;
		var stored = [passed];
		Sys.println("passed out " + callIt(passed, 5) + " " + stored[0](6) + " " + makeAdder(4)(5) + " " + passed(7));

		// A closure calling its copy of a known local, and literals declared in a loop
		var base = (x:Int) -> x + i;
		var outer = (x:Int) -> base(x) * 2;
		var made = [];
		for (k in 0...3) {
			var times = (x:Int) -> x * k;
			made.push(times(10) + outer(k));
		}
		Sys.println("captured copy " + outer(1) + " in a loop " + made);

		// Fewer arguments than the literal takes, and a throw from a known call
		var opt = (x:Int, ?y:Int = 3) -> x * y;
		var thrower = (x:Int) -> {
			if (x == 2)
				throw "two";
			return x;
		};
		var caught = [];
		for (k in 0...4)
			caught.push(try Std.string(thrower(k)) catch (e:String) e);
		Sys.println("optional " + opt(2) + " " + opt(2, 5) + " throws " + caught);

		// A known call in a recursive function
		Sys.println("recursion " + recurse(300));
	}
}
