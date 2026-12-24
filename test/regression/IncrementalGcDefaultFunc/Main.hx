import cpp.vm.Gc;
#if HXCPP_GC_INCREMENTAL
import hxcpp.gc.Incremental;
#end

// Haxe stores the default closure of a dynamic method with a plain assignment,
// clean = new __default_clean(this), so the closure's constructor makes the write
// barrier. Without it a collection that found the object before its closures were
// made freed them: a slice of an incremental cycle, or a generational collection.
class Pool {
	public var id:Int;
	public dynamic function clean(value:Int):Int return id + value;
	public dynamic function create():Int return id * 2;
	public function new(id:Int) this.id = id;
}

class Node {
	public var a:Int;
	public var next:Node;
	public function new(a:Int) this.a = a;
}

class Main {
	static inline var COUNT = 64;
	static var pools:Array<Pool>;
	static var junk:Array<Node>;

	// Leaves the objects as they are while being constructed, before their
	// default closures are made
	static function strip() {
		for (pool in pools) {
			pool.clean = null;
			pool.create = null;
		}
	}

	// What the generated constructor calls. Run off the main stack's live
	// frames, so no stale word of it holds the new closures
	@:noInline static function build() {
		for (pool in pools)
			untyped __cpp__("::Pool_obj::__alloc_dynamic_functions(HX_CTX_GET, {0}.mPtr)", pool);
	}

	// Overwrites the stack below, and then freed memory
	@:noInline static function scrub(depth:Int):Int {
		untyped __cpp__("volatile char bytes[512]; for (int i = 0; i < 512; i++) bytes[i] = 0");
		return depth == 0 ? 0 : 1 + scrub(depth - 1);
	}

	static function churn() {
		junk = [for (i in 0...200000) new Node(i)];
		junk = null;
	}

	static function intact():Bool {
		for (i in 0...COUNT)
			if (pools[i].clean(1) != i + 1 || pools[i].create() != i * 2)
				return false;
		return true;
	}

	static function main() {
		Gc.enable(false);
		pools = [for (i in 0...COUNT) new Pool(i)];
		strip();
		// Under the generational collector the objects are old from here
		Gc.run(true);

		#if (HXCPP_GC_INCREMENTAL && HXCPP_GC_INCREMENTAL_TEST)
		var ballast = [for (i in 0...20000) new Node(i)];
		untyped __cpp__("__hxcpp_gc_incremental_test(0,{0}.mPtr)", pools[COUNT - 1]);
		var scanned = false;
		for (_ in 0...10000) {
			Incremental.step(0.1);
			if (untyped __cpp__("__hxcpp_gc_incremental_test(1)")) {
				scanned = Incremental.isActive();
				break;
			}
		}
		if (!scanned)
			throw "the pools were not scanned part way through a cycle";
		build();
		scrub(20);
		untyped __cpp__("__hxcpp_gc_incremental_test(4)");
		for (_ in 0...10000)
			if (!Incremental.step(0.1))
				break;
		if (ballast.length != 20000 || Incremental.isActive())
			throw "the cycle did not finish";
		#else
		build();
		scrub(20);
		Gc.run(false);
		#end
		churn();
		Sys.println("closures made after their object was marked are kept: " + intact());
		Gc.run(true);
		churn();
		Sys.println("and by the next collection: " + intact());
		Gc.enable(true);
	}
}
