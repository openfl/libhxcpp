// hxc's -D cpp-typed-calls writes a call through a function value whose
// arguments are each exactly an Int, a Float or a Bool, and whose result is
// wanted as one of those or not at all, as a call of libhxcpp's
// ::hx::callScript_<arguments><result>, which HostCalls.hx makes as hxc would.
// A script closure that takes those types gets the values as they are, and its
// result comes back as one, under the JIT straight from its compiled code; any
// other function value runs through __run, its result converted as generated
// code converts a Dynamic. Each mix of argument and result types, a bound
// method, a static function, many calls in a row, a null function, and closures
// whose types only an unsafe cast allows.
// The same closures run compiled into the host, then as a script with the JIT
// off and on, and print the same lines each time.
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

// The same closures as Script.hx, compiled into the host
class CompiledCounter {
	public var total = 0;

	public function new() {}

	public function add(x:Int):Int {
		total += x;
		return total;
	}
}

class Compiled {
	static function twice(x:Int):Int
		return x * 2;

	public static function run() {
		var k = 3;
		var log = "";
		Sys.println("i " + HostCalls.i(() -> k * 5));
		Sys.println("f " + HostCalls.f(() -> k * 0.5));
		Sys.println("b " + HostCalls.b(() -> k > 2));
		HostCalls.v(() -> {
			log += " v";
		});
		Sys.println("ii " + HostCalls.ii(x -> x * k + 1, 4));
		Sys.println("fi " + HostCalls.fi(x -> Std.int(x * 4), 1.75));
		Sys.println("bi " + HostCalls.bi(b -> b ? k : -k, false));
		Sys.println("if " + HostCalls.if_(x -> x * 0.25, 7));
		Sys.println("ff " + HostCalls.ff(x -> x * 0.5 + 0.25, 2.5));
		Sys.println("bf " + HostCalls.bf(b -> b ? 0.75 : -0.75, true));
		Sys.println("ib " + HostCalls.ib(x -> x > k, 5));
		Sys.println("fb " + HostCalls.fb(x -> x < 1.5, 2.0));
		Sys.println("bb " + HostCalls.bb(b -> !b, true));
		HostCalls.iv(x -> {
			log += " i" + x;
		}, 7);
		HostCalls.fv(x -> {
			log += " f" + x;
		}, 0.5);
		HostCalls.bv(b -> {
			log += " b" + b;
		}, true);
		Sys.println("iff " + HostCalls.iff((a, x) -> a + x, 2, 0.25));
		Sys.println("fbi " + HostCalls.fbi((x, b) -> b ? Std.int(x) : -1, 3.5, true));
		Sys.println("bib " + HostCalls.bib((b, a) -> b && a > k, true, 4));
		Sys.println("ifbi " + HostCalls.ifbi((a, x, b) -> b ? a + Std.int(x * 2) : a, 2, 1.5, true));
		HostCalls.bfiv((b, x, a) -> {
			log += " " + b + x + a;
		}, false, 1.25, 9);
		Sys.println("ifbif " + HostCalls.ifbif((a, x, b, c) -> b ? a * x + c : x, 4, 0.5, true, 1));
		Sys.println("ffffb " + HostCalls.ffffb((a, b, c, d) -> a + b == c + d, 0.5, 1.5, 1.0, 1.0));
		Sys.println("no result:" + log);
		var counter = new CompiledCounter();
		HostCalls.ii(counter.add, 5);
		Sys.println("bound method " + HostCalls.ii(counter.add, 6));
		Sys.println("static function " + HostCalls.ii(twice, 21));
		Sys.println("repeated " + HostCalls.repeat(x -> x & 7, 1000));
		Sys.println("null function " + HostCalls.callNull());
		Sys.println("Float result as Int " + HostCalls.ii(cast((x:Int) -> x * 0.5), 5));
		Sys.println("Int result as Bool " + HostCalls.b(cast(() -> 5)));
		Sys.println("Int result as Float " + HostCalls.f(cast(() -> 3)));
		Sys.println("Int argument for a Float " + HostCalls.ii(cast((x:Float) -> Std.int(x * 2)), 3));
		Sys.println("null result as Int " + HostCalls.i(cast(() -> null)));
	}
}
