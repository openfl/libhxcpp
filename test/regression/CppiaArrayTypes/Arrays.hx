class Item {
	public final name:String;

	public function new(name:String)
		this.name = name;

	public function toString()
		return name;
}

// The arrays the scripts are given: each lies in the middle of a larger one
class Arrays {
	public static inline final BEFORE = 8;
	public static inline final SIZE = 4;
	public static inline final BLOCK = 64;

	static final guardedBytes = new Guarded<cpp.UInt8>(1, 99);
	static final guardedBools = new Guarded<Bool>(false, true);
	static final guardedInts = new Guarded<Int>(1, 99);
	static final guardedSingles = new Guarded<cpp.Float32>(1.5, 99.5);
	static final guardedFloats = new Guarded<Float>(1.5, 99.5);
	static final guardedStrings = new Guarded<String>("in", "out");
	static final guardedItems = new Guarded<Item>(new Item("in"), new Item("out"));

	public static final bytes = guardedBytes.view;
	public static final bools = guardedBools.view;
	public static final ints = guardedInts.view;
	public static final singles = guardedSingles.view;
	public static final floats = guardedFloats.view;
	public static final strings = guardedStrings.view;
	public static final items = guardedItems.view;
	public static var dynamics:Array<Dynamic>;
	public static var int64s:Array<haxe.Int64>;

	public static function reset() {
		guardedBytes.reset();
		guardedBools.reset();
		guardedInts.reset();
		guardedSingles.reset();
		guardedFloats.reset();
		guardedStrings.reset();
		guardedItems.reset();
		dynamics = [1, "in", 1.5, null];
		int64s = [for (i in 1...4) haxe.Int64.ofInt(i)];
	}

	public static function intact():Bool
		return guardedBytes.intact() && guardedBools.intact() && guardedInts.intact() && guardedSingles.intact()
			&& guardedFloats.intact() && guardedStrings.intact() && guardedItems.intact();

	public static function changed():Int
		return guardedBytes.changed() + guardedBools.changed() + guardedInts.changed() + guardedSingles.changed()
			+ guardedFloats.changed() + guardedStrings.changed() + guardedItems.changed();
}
