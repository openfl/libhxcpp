class Item {
	public final name:String;

	public function new(name:String)
		this.name = name;

	public function toString()
		return name;
}

// The arrays the scripts are given
class Arrays {
	public static inline final BEFORE = 8;
	public static inline final SIZE = 4;
	public static inline final BLOCK = 32;

	static final guardedInts = new Guarded<Int>(1, 99);
	static final guardedFloats = new Guarded<Float>(1.5, 99.5);
	static final guardedSingles = new Guarded<cpp.Float32>(1.5, 99.5);
	static final guardedBools = new Guarded<Bool>(false, true);
	static final guardedStrings = new Guarded<String>("in", "out");
	static final guardedItems = new Guarded<Item>(new Item("in"), new Item("out"));

	public static final ints = guardedInts.view;
	public static final floats = guardedFloats.view;
	public static final singles = guardedSingles.view;
	public static final bools = guardedBools.view;
	public static final strings = guardedStrings.view;
	public static final items = guardedItems.view;
	public static var dynamics:Array<Dynamic>;
	// A String in a Dynamic is one object, which every variable that holds it shares
	public static var text:Dynamic;

	public static function reset() {
		guardedInts.reset();
		guardedFloats.reset();
		guardedSingles.reset();
		guardedBools.reset();
		guardedStrings.reset();
		guardedItems.reset();
		dynamics = [1, "in", 1.5, null];
		text = "abcdefghijklmnopqrstuvwxyz".substr(0, SIZE);
	}

	public static function intact():Bool
		return guardedInts.intact() && guardedFloats.intact() && guardedSingles.intact() && guardedBools.intact()
			&& guardedStrings.intact() && guardedItems.intact();

	public static function changed():Int
		return guardedInts.changed() + guardedFloats.changed() + guardedSingles.changed() + guardedBools.changed()
			+ guardedStrings.changed() + guardedItems.changed();
}
