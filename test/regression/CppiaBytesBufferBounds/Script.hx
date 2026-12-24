import haxe.io.Bytes;
import haxe.io.BytesData;
import haxe.io.Error;

class Script {
	static var data:BytesData;
	static var bytes:Bytes;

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

	static function check(name:String, size:Int, call:Int->Void, far:Bool) {
		var wrong = [];
		if (!far) {
			for (pos in [0, Guarded.SIZE - size]) {
				Guarded.reset();
				var got = outcome(() -> call(pos));
				if (got != "passed" || !Guarded.othersIntact())
					wrong.push('$pos $got');
			}
		}
		// A size added to the first two of the far ones is past the largest Int
		var outside = far ? [0x7fffffff, 0x7fffffff - size + 1, -0x7fffffff - 1] : [
			-1,
			-size,
			Guarded.SIZE - size + 1,
			Guarded.SIZE,
			Guarded.BLOCK - Guarded.BEFORE - size
		];
		for (pos in outside) {
			Guarded.reset();
			var got = outcome(() -> call(pos));
			if (got != "threw" || !Guarded.othersIntact() || !Guarded.arrayIntact())
				wrong.push('$pos $got');
		}
		Sys.println('$name${far ? " far out" : ""}: ${wrong.length == 0 ? "ok" : "wrong at " + wrong.join(", ")}');
	}

	static function getByte(pos:Int):Int
		return untyped __global__.__hxcpp_memory_get_byte(data, pos);

	static function getI16(pos:Int):Int
		return untyped __global__.__hxcpp_memory_get_i16(data, pos);

	static function getUi16(pos:Int):Int
		return untyped __global__.__hxcpp_memory_get_ui16(data, pos);

	static function getI32(pos:Int):Int
		return untyped __global__.__hxcpp_memory_get_i32(data, pos);

	static function getUi32(pos:Int):Int
		return untyped __global__.__hxcpp_memory_get_ui32(data, pos);

	static function getFloat(pos:Int):Float
		return untyped __global__.__hxcpp_memory_get_float(data, pos);

	static function getDouble(pos:Int):Float
		return untyped __global__.__hxcpp_memory_get_double(data, pos);

	static function setByte(pos:Int):Void
		untyped __global__.__hxcpp_memory_set_byte(data, pos, 1);

	static function setI16(pos:Int):Void
		untyped __global__.__hxcpp_memory_set_i16(data, pos, 1);

	static function setUi16(pos:Int):Void
		untyped __global__.__hxcpp_memory_set_ui16(data, pos, 1);

	static function setI32(pos:Int):Void
		untyped __global__.__hxcpp_memory_set_i32(data, pos, 1);

	static function setUi32(pos:Int):Void
		untyped __global__.__hxcpp_memory_set_ui32(data, pos, 1);

	static function setFloat(pos:Int):Void
		untyped __global__.__hxcpp_memory_set_float(data, pos, 1.5);

	static function setDouble(pos:Int):Void
		untyped __global__.__hxcpp_memory_set_double(data, pos, 1.5);

	static function checkAll(far:Bool) {
		check("get_byte", 1, pos -> getByte(pos), far);
		check("get_i16", 2, pos -> getI16(pos), far);
		check("get_ui16", 2, pos -> getUi16(pos), far);
		check("get_i32", 4, pos -> getI32(pos), far);
		check("get_ui32", 4, pos -> getUi32(pos), far);
		check("get_float", 4, pos -> getFloat(pos), far);
		check("get_double", 8, pos -> getDouble(pos), far);
		check("set_byte", 1, setByte, far);
		check("set_i16", 2, setI16, far);
		check("set_ui16", 2, setUi16, far);
		check("set_i32", 4, setI32, far);
		check("set_ui32", 4, setUi32, far);
		check("set_float", 4, setFloat, far);
		check("set_double", 8, setDouble, far);
		check("Bytes.getFloat", 4, pos -> bytes.getFloat(pos), far);
		check("Bytes.getDouble", 8, pos -> bytes.getDouble(pos), far);
		check("Bytes.setFloat", 4, pos -> bytes.setFloat(pos, 1.5), far);
		check("Bytes.setDouble", 8, pos -> bytes.setDouble(pos, 1.5), far);
		check("Bytes.getString", 5, pos -> bytes.getString(pos, 5), far);
	}

	static function main() {
		data = Guarded.data;
		bytes = Guarded.bytes;
		var held:Dynamic = bytes;
		held.length = 1 << 20;
		Sys.println("length " + bytes.length);
		checkAll(false);

		Guarded.reset();
		Sys.println("getString whole: " + bytes.getString(0, Guarded.SIZE));
		Sys.println("getString one more: " + outcome(() -> bytes.getString(0, Guarded.SIZE + 1)));
		held.length = Guarded.SIZE + 1;
		Sys.println("toString one more: " + outcome(() -> bytes.toString()));
		held.length = 1 << 20;
		Sys.println("fill: " + outcome(() -> bytes.fill(8, 1 << 10, 0x42)) + ", others intact " + Guarded.othersIntact());
		Sys.println("filled: " + bytes.getString(0, Guarded.SIZE));

		// Before the check these reached memory that need not be there
		checkAll(true);
	}
}
