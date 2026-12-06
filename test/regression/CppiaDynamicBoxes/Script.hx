// The same cases as Compiled in Main.hx, run as a script
class Script {
	static function main() {
		var ints = [-2, -1, 0, 1, 255, 256, 1000, 1023, 1024, 1025, 70000, -70000, 0x7fffffff];
		var floats = [-1.0, 0.0, -0.0, 0.5, 255.0, 256.0, 300.0, 1023.0, 1024.0, -2.0, 1e300];

		Sys.println('host ints ${HostBoxes.ints(ints, x -> x)}');
		Sys.println('host floats ${HostBoxes.floats(floats, x -> x)}');

		var out = [];
		for (i in ints) {
			var d:Dynamic = i;
			out.push(HostBoxes.describe(d));
		}
		Sys.println('script ints ${out.join(", ")}');
		out = [];
		for (f in floats) {
			var d:Dynamic = f;
			out.push(HostBoxes.describe(d));
		}
		Sys.println('script floats ${out.join(", ")}');

		// Shared boxes and new ones, kept through a collection
		var kept:Array<Dynamic> = [for (i in 0...6000) i - 1000];
		var floatsKept:Array<Dynamic> = [for (i in 0...3000) i * 0.5];
		cpp.vm.Gc.run(true);
		var t = 0.0;
		for (d in kept)
			t += d;
		for (d in floatsKept)
			t += d;
		Sys.println('kept $t ${kept[0]} ${kept[1500]} ${kept[5999]} ${floatsKept[2999]}');

		var bias = 0;
		Sys.println('sum ${HostBoxes.sum(5000, x -> (x * 7 + bias++) % 3000 - 500)}');
	}
}
