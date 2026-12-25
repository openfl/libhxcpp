import haxe.ds.Vector;

class Item {
	public final name:String;

	public function new(name:String)
		this.name = name;
}

// The arrays the script is given, as it sees them
class Arrays {
	public static inline final BEFORE = 8;
	public static inline final SIZE = 4;
	public static inline final BLOCK = 24;
	public static inline final AFTER = BLOCK - BEFORE;

	static var guardedInts:Guarded<Int>;
	static var guardedFloats:Guarded<Float>;
	static var guardedSingles:Guarded<cpp.Float32>;
	static var guardedBools:Guarded<Bool>;
	static var guardedBytes:Guarded<cpp.UInt8>;
	static var guardedStrings:Guarded<String>;
	static var guardedItems:Guarded<Item>;

	public static var ints:Vector<Int>;
	public static var floats:Vector<Float>;
	public static var singles:Vector<cpp.Float32>;
	public static var bools:Vector<Bool>;
	public static var bytes:Vector<cpp.UInt8>;
	public static var strings:Vector<String>;
	public static var items:Vector<Item>;

	public static function make() {
		guardedInts = new Guarded<Int>(1, 99);
		guardedFloats = new Guarded<Float>(1.5, 99.5);
		guardedSingles = new Guarded<cpp.Float32>(1.5, 99.5);
		guardedBools = new Guarded<Bool>(true, true);
		guardedBytes = new Guarded<cpp.UInt8>(1, 99);
		guardedStrings = new Guarded<String>("in", "out");
		guardedItems = new Guarded<Item>(new Item("in"), new Item("out"));
		ints = Vector.fromData(guardedInts.view);
		floats = Vector.fromData(guardedFloats.view);
		singles = Vector.fromData(guardedSingles.view);
		bools = Vector.fromData(guardedBools.view);
		bytes = Vector.fromData(guardedBytes.view);
		strings = Vector.fromData(guardedStrings.view);
		items = Vector.fromData(guardedItems.view);
	}

	public static function reset() {
		guardedInts.reset();
		guardedFloats.reset();
		guardedSingles.reset();
		guardedBools.reset();
		guardedBytes.reset();
		guardedStrings.reset();
		guardedItems.reset();
	}

	public static function intactBut(position:Int):Bool {
		return guardedInts.intactBut(position) && guardedFloats.intactBut(position) && guardedSingles.intactBut(position)
			&& guardedBools.intactBut(position) && guardedBytes.intactBut(position) && guardedStrings.intactBut(position)
			&& guardedItems.intactBut(position);
	}
}
