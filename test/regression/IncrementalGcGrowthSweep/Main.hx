import cpp.vm.Gc;
#if HXCPP_GC_INCREMENTAL
import hxcpp.gc.Incremental;
#end

class Node {
	public var value:Int;
	public function new(value:Int) this.value = value;
}

class Main {
	static var kept:Array<Node>;

	// One object in eight stays, so its rows stay marked and the dead ones beside
	// it keep their start bits until something clears them.
	static function churn(inObjects:Int, inGrow:Int) {
		for (i in 0...inObjects) {
			var node = new Node(i);
			if ((i & 7) == 0) {
				if (Std.random(inGrow) == 0)
					kept.push(node);
				else
					kept[Std.random(kept.length)] = node;
			}
		}
	}

	static function main() {
		#if HXCPP_GC_INCREMENTAL
		kept = [for (i in 0...100000) new Node(i)];
		Gc.run(true);

		// The heap grows several times over, as while a program loads, so the
		// sweep finds more blocks at each collection than at the one before.
		var start:Float = Incremental.getStats().cycles;
		var oldest = 0;
		var cycles = 0.0;
		// A mark id takes 16 cycles to come round, and a heap can reach this size in
		// fewer, as it did in 14 on a 32 bit CI runner.
		while (cycles < 40 && (kept.length < 900000 || cycles < 16)) {
			churn(400000, 6);
			var age:Int = untyped __cpp__("__hxcpp_gc_incremental_test(10, nullptr)");
			if (age > oldest)
				oldest = age;
			var now:Float = Incremental.getStats().cycles;
			cycles = now - start;
		}
		if (oldest > 14 || cycles < 16)
			Sys.stderr().writeString('a start bit of age $oldest, $cycles cycles, ${kept.length} objects\n');
		Sys.println("start bits go before their mark id returns while the heap grows: " + (oldest <= 14 && cycles >= 16));
		#else
		Sys.println("start bits go before their mark id returns while the heap grows: true");
		#end
	}
}
