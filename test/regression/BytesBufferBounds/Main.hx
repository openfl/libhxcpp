import cpp.UInt8;
import haxe.io.Bytes;
import haxe.io.BytesData;
import haxe.io.Error;

// The functions that read and write values in a byte buffer used any position
// they were given. Bytes compares a position with its own length, which can be
// set through a Dynamic, and adds the value's size to it, which can pass the
// largest Int, so a position outside the array reached them and they read or
// wrote other memory. They check the array's own length now. Each is called at
// the first and the last position it fits, one past each end and further out,
// on an array over the middle of a block whose other bytes show a stray write.
class Main {
	static inline final BEFORE = 16;
	static inline final SIZE = 16;
	static inline final BLOCK = 48;

	static var block:cpp.Pointer<UInt8>;
	static var data:BytesData;
	static var bytes:Bytes;

	static function reset() {
		for (i in 0...BLOCK)
			block[i] = i >= BEFORE && i < BEFORE + SIZE ? 0x41 : 0xAA;
	}

	static function othersIntact():Bool {
		for (i in 0...BLOCK)
			if ((i < BEFORE || i >= BEFORE + SIZE) && block[i] != 0xAA)
				return false;
		return true;
	}

	static function arrayIntact():Bool {
		for (i in BEFORE...BEFORE + SIZE)
			if (block[i] != 0x41)
				return false;
		return true;
	}

	static function outcome(call:Void->Void):String {
		return try {
			call();
			"passed";
		} catch (e:Error) {
			// What Bytes throws where its own check finds the position
			e == OutsideBounds ? "threw" : "threw " + e;
		} catch (e:Dynamic) {
			e == "Index Out of Bounds" ? "threw" : "threw " + e;
		}
	}

	static function check(name:String, size:Int, call:Int->Void, far = false) {
		var wrong = [];
		if (!far) {
			for (pos in [0, SIZE - size]) {
				reset();
				var got = outcome(() -> call(pos));
				if (got != "passed" || !othersIntact())
					wrong.push('$pos $got');
			}
		}
		// A size added to the first two of the far ones is past the largest Int
		var outside = far ? [0x7fffffff, 0x7fffffff - size + 1, -0x7fffffff - 1] : [-1, -size, SIZE - size + 1, SIZE, BLOCK - BEFORE - size];
		for (pos in outside) {
			reset();
			var got = outcome(() -> call(pos));
			if (got != "threw" || !othersIntact() || !arrayIntact())
				wrong.push('$pos $got');
		}
		Sys.println('$name${far ? " far out" : ""}: ${wrong.length == 0 ? "ok" : "wrong at " + wrong.join(", ")}');
	}

	static function checkAll(far:Bool) {
		check("get_byte", 1, pos -> untyped __global__.__hxcpp_memory_get_byte(data, pos), far);
		check("get_i16", 2, pos -> untyped __global__.__hxcpp_memory_get_i16(data, pos), far);
		check("get_ui16", 2, pos -> untyped __global__.__hxcpp_memory_get_ui16(data, pos), far);
		check("get_i32", 4, pos -> untyped __global__.__hxcpp_memory_get_i32(data, pos), far);
		check("get_ui32", 4, pos -> untyped __global__.__hxcpp_memory_get_ui32(data, pos), far);
		check("get_f32", 4, pos -> untyped __global__.__hxcpp_memory_get_f32(data, pos), far);
		check("get_float", 4, pos -> untyped __global__.__hxcpp_memory_get_float(data, pos), far);
		check("get_double", 8, pos -> untyped __global__.__hxcpp_memory_get_double(data, pos), far);
		check("set_byte", 1, pos -> untyped __global__.__hxcpp_memory_set_byte(data, pos, 1), far);
		check("set_i16", 2, pos -> untyped __global__.__hxcpp_memory_set_i16(data, pos, 1), far);
		check("set_ui16", 2, pos -> untyped __global__.__hxcpp_memory_set_ui16(data, pos, 1), far);
		check("set_i32", 4, pos -> untyped __global__.__hxcpp_memory_set_i32(data, pos, 1), far);
		check("set_ui32", 4, pos -> untyped __global__.__hxcpp_memory_set_ui32(data, pos, 1), far);
		check("set_f32", 4, pos -> untyped __global__.__hxcpp_memory_set_f32(data, pos, 1.5), far);
		check("set_float", 4, pos -> untyped __global__.__hxcpp_memory_set_float(data, pos, 1.5), far);
		check("set_double", 8, pos -> untyped __global__.__hxcpp_memory_set_double(data, pos, 1.5), far);
		check("Bytes.getFloat", 4, pos -> bytes.getFloat(pos), far);
		check("Bytes.getDouble", 8, pos -> bytes.getDouble(pos), far);
		check("Bytes.setFloat", 4, pos -> bytes.setFloat(pos, 1.5), far);
		check("Bytes.setDouble", 8, pos -> bytes.setDouble(pos, 1.5), far);
		check("Bytes.getString", 5, pos -> bytes.getString(pos, 5), far);
	}

	static function main() {
		block = cpp.Stdlib.malloc(BLOCK);
		reset();
		data = [];
		cpp.NativeArray.setUnmanagedData(data, cast block.add(BEFORE), SIZE);
		bytes = Bytes.ofData(data);
		Sys.println("length " + bytes.length);
		var held:Dynamic = bytes;
		held.length = 1 << 20;
		Sys.println("length " + bytes.length);

		checkAll(false);

		// The whole array and one byte more
		reset();
		Sys.println("getString whole: " + bytes.getString(0, SIZE));
		Sys.println("getString one more: " + outcome(() -> bytes.getString(0, SIZE + 1)));
		Sys.println("getString nothing at the end: '" + bytes.getString(SIZE, 0) + "'");
		held.length = SIZE + 1;
		Sys.println("toString one more: " + outcome(() -> bytes.toString()));

		// A String over the bytes themselves, which takes its text's encoding from
		// the word before them, so these are the runtime's own
		var own = Bytes.ofString("0123456789abcdef");
		Sys.println("stringReference whole: " + cpp.Lib.stringReference(own));
		(own : Dynamic).length = SIZE + 1;
		Sys.println("stringReference one more: " + outcome(() -> cpp.Lib.stringReference(own)));
		held.length = 1 << 20;

		// fill stops at the array's end, and blit checks both arrays
		Sys.println("fill: " + outcome(() -> bytes.fill(8, 1 << 10, 0x42)) + ", others intact " + othersIntact());
		Sys.println("filled: " + bytes.getString(0, SIZE));
		var out = Bytes.alloc(SIZE + 1);
		try {
			out.blit(0, bytes, 0, SIZE + 1);
			Sys.println("blit passed");
		} catch (e:Dynamic) {
			Sys.println("blit: " + e);
		}

		// Before the check these reached memory that need not be there
		checkAll(true);
		Sys.println("getString long: " + outcome(() -> bytes.getString(8, 0x7fffffff)));
		data = [];
		bytes = Bytes.ofData(data);
		held = bytes;
		held.length = 1 << 20;
		Sys.println("empty get_byte: " + outcome(() -> untyped __global__.__hxcpp_memory_get_byte(data, 0)));
		Sys.println("empty set_byte: " + outcome(() -> untyped __global__.__hxcpp_memory_set_byte(data, 0, 1)));
		Sys.println("empty getDouble: " + outcome(() -> bytes.getDouble(0)));
		Sys.println("empty setDouble: " + outcome(() -> bytes.setDouble(0, 1)));
		Sys.println("empty getString: " + outcome(() -> bytes.getString(0, 1)));
		Sys.println("empty fill: " + outcome(() -> bytes.fill(0, 1, 1)));
	}
}
