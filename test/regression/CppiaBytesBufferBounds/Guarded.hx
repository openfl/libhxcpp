import cpp.UInt8;
import haxe.io.Bytes;
import haxe.io.BytesData;

// An array over the middle of a block whose other bytes show a stray write
class Guarded {
	public static inline final BEFORE = 16;
	public static inline final SIZE = 16;
	public static inline final BLOCK = 48;

	static var block:cpp.Pointer<UInt8>;

	public static var data:BytesData;
	public static var bytes:Bytes;

	public static function make() {
		block = cpp.Stdlib.malloc(BLOCK);
		data = [];
		cpp.NativeArray.setUnmanagedData(data, cast block.add(BEFORE), SIZE);
		bytes = Bytes.ofData(data);
		reset();
	}

	public static function reset() {
		for (i in 0...BLOCK)
			block[i] = i >= BEFORE && i < BEFORE + SIZE ? 0x41 : 0xAA;
	}

	public static function othersIntact():Bool {
		for (i in 0...BLOCK)
			if ((i < BEFORE || i >= BEFORE + SIZE) && block[i] != 0xAA)
				return false;
		return true;
	}

	public static function arrayIntact():Bool {
		for (i in BEFORE...BEFORE + SIZE)
			if (block[i] != 0x41)
				return false;
		return true;
	}
}
