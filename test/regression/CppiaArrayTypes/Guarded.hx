// An array over the middle of a larger one, whose other elements show a stray
// read or write
@:generic
class Guarded<T> {
	final block:Array<T>;
	final inside:T;
	final outside:T;

	public final view:Array<T>;

	public function new(inside:T, outside:T) {
		this.inside = inside;
		this.outside = outside;
		block = [for (i in 0...Arrays.BLOCK) outside];
		view = [];
		reset();
	}

	public function reset() {
		for (i in 0...Arrays.BLOCK)
			block[i] = isInside(i) ? inside : outside;
		cpp.NativeArray.setUnmanagedData(view, cpp.Pointer.arrayElem(block, Arrays.BEFORE), Arrays.SIZE);
	}

	// Whether every element around the array is as it was
	public function intact():Bool {
		for (i in 0...Arrays.BLOCK)
			if (!isInside(i) && block[i] != outside)
				return false;
		return true;
	}

	// How many of the array's own elements are not as they were
	public function changed():Int {
		var count = 0;
		for (i in Arrays.BEFORE...Arrays.BEFORE + Arrays.SIZE)
			if (block[i] != inside)
				count++;
		return count;
	}

	inline function isInside(i:Int):Bool
		return i >= Arrays.BEFORE && i < Arrays.BEFORE + Arrays.SIZE;
}
