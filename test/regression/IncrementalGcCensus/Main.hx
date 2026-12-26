import cpp.vm.Gc;
#if HXCPP_GC_INCREMENTAL
import hxcpp.gc.Incremental;
#end

class Counted {
	public var next:Counted;

	public function new(n:Counted)
		next = n;
}

// With HXCPP_GC_INCREMENTAL. It prints the same without.
// A census counts what its collection marks, on one thread. With a cycle part
// done, the collection finished that cycle instead: what its earlier slices had
// marked went uncounted, and the marking threads counted the rest all at once in
// one table with no lock, which lost counts, corrupted the C++ heap or crashed.
class Main {
	static inline var CHAINS = 20000;
	static inline var LENGTH = 10;
	static inline var ROUNDS = 40;

	static function counted():Int {
		var census:Array<Dynamic> = untyped __global__.__hxcpp_gc_census();
		for (row in census)
			if (row.name == "Counted")
				return row.count;
		return 0;
	}

	static function main() {
		var keep = [];
		for (i in 0...CHAINS) {
			var head:Counted = null;
			for (j in 0...LENGTH)
				head = new Counted(head);
			keep.push(head);
		}
		var right = 0, during = 0;
		#if HXCPP_GC_INCREMENTAL
		Gc.enable(false);
		#end
		for (round in 0...ROUNDS) {
			#if HXCPP_GC_INCREMENTAL
			// Leaves cycles at different points
			for (i in 0...1 + round % 4)
				Incremental.step(0.05);
			if (Incremental.isActive())
				during++;
			#else
			during++;
			#end
			if (counted() == CHAINS * LENGTH)
				right++;
		}
		#if HXCPP_GC_INCREMENTAL
		Gc.enable(true);
		#end
		Sys.println("a cycle was part done: " + (during > 0));
		Sys.println("right in " + right + " of " + ROUNDS);
		Sys.println("kept " + keep.length);
	}
}
