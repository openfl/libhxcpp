// An array over the middle of a larger one, whose other elements show a stray write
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
			block[i] = i >= Arrays.BEFORE && i < Arrays.BEFORE + Arrays.SIZE ? inside : outside;
		cpp.NativeArray.setUnmanagedData(view, cpp.Pointer.arrayElem(block, Arrays.BEFORE), Arrays.SIZE);
	}

	// Whether only the element at the given position may have changed
	public function intactBut(position:Int):Bool {
		if (view.length != Arrays.SIZE)
			return false;
		for (i in 0...Arrays.BLOCK)
			if (i != Arrays.BEFORE + position && block[i] != (i >= Arrays.BEFORE && i < Arrays.BEFORE + Arrays.SIZE ? inside : outside))
				return false;
		return true;
	}
}
