import Arrays.Item;
import haxe.ds.Vector;

class Script {
	static final near = [-1, -Arrays.BEFORE, Arrays.SIZE, Arrays.SIZE + 1, Arrays.AFTER - 1];
	// Without a check these reached memory that need not be there
	static final far = [1 << 28, 0x7fffffff, -(1 << 28), -0x7fffffff - 1];

	static function report(name:String, wrong:Array<String>)
		Sys.println('$name: ${wrong.length == 0 ? "ok" : "wrong at " + wrong.join(", ")}');

	static function reads(name:String, read:Int->String, inside:String, zero:String, outside:Array<Int>) {
		var wrong = [];
		Arrays.reset();
		for (i in [0, Arrays.SIZE - 1]) {
			var got = read(i);
			if (got != inside)
				wrong.push('$i $got');
		}
		for (i in outside) {
			var got = read(i);
			if (got != zero || !Arrays.intactBut(-1000))
				wrong.push('$i $got');
		}
		report(name, wrong);
	}

	// write gives the value of the assignment, which is what was assigned
	// whether or not it was stored
	static function writes(name:String, write:Int->String, read:Int->String, value:String, outside:Array<Int>) {
		var wrong = [];
		for (i in [0, Arrays.SIZE - 1]) {
			Arrays.reset();
			var got = write(i);
			if (got != value || read(i) != value || !Arrays.intactBut(i))
				wrong.push('$i $got');
		}
		for (i in outside) {
			Arrays.reset();
			var got = write(i);
			if (got != value || !Arrays.intactBut(-1000))
				wrong.push('$i $got');
		}
		Arrays.reset();
		report(name, wrong);
	}

	// Each reads or writes as its own type, as the JIT loads and stores an
	// element without a call only when it is not boxed

	static function getInt(i:Int):Int
		return Arrays.ints[i];

	static function getIntAsFloat(i:Int):Float
		return Arrays.ints[i];

	static function getIntAsDynamic(i:Int):Dynamic
		return Arrays.ints[i];

	static function getFloat(i:Int):Float
		return Arrays.floats[i];

	static function getFloatAsDynamic(i:Int):Dynamic
		return Arrays.floats[i];

	static function getSingle(i:Int):Float
		return Arrays.singles[i];

	static function getBool(i:Int):Bool
		return Arrays.bools[i];

	static function getByte(i:Int):Int
		return Arrays.bytes[i];

	static function getFast(i:Int):Int
		return haxe.io.Bytes.fastGet(Arrays.bytes.toData(), i);

	static function getString(i:Int):String
		return Arrays.strings[i];

	static function getStringAsDynamic(i:Int):Dynamic
		return Arrays.strings[i];

	static function getItem(i:Int):Item
		return Arrays.items[i];

	static function getItemAsDynamic(i:Int):Dynamic
		return Arrays.items[i];

	static function setInt(i:Int):Int
		return Arrays.ints[i] = 7;

	static function setFloat(i:Int):Float
		return Arrays.floats[i] = 7.5;

	static function setSingle(i:Int):Float
		return Arrays.singles[i] = 7.5;

	static function setBool(i:Int):Bool
		return Arrays.bools[i] = false;

	static function setByte(i:Int):Int
		return Arrays.bytes[i] = 7;

	static function setString(i:Int):String
		return Arrays.strings[i] = "set";

	static function setItem(i:Int):Item
		return Arrays.items[i] = new Item("set");

	// As statements, whose value nothing takes
	static function setAll(i:Int):String {
		Arrays.ints[i] = 7;
		Arrays.floats[i] = 7;
		Arrays.singles[i] = 7;
		Arrays.bools[i] = false;
		Arrays.bytes[i] = 7;
		Arrays.strings[i] = "set";
		Arrays.items[i] = null;
		return "7";
	}

	static function addInt(i:Int):String {
		Arrays.ints[i] += 6;
		Arrays.ints[i]++;
		Arrays.ints[i]--;
		return "7";
	}

	static function name(item:Null<Item>):String
		return item == null ? "null" : item.name;

	static function checkAll(outside:Array<Int>) {
		reads("Int read", i -> Std.string(getInt(i)), "1", "0", outside);
		reads("Int read as Float", i -> Std.string(getIntAsFloat(i)), "1", "0", outside);
		reads("Int read as Dynamic", i -> Std.string(getIntAsDynamic(i)), "1", "0", outside);
		reads("Float read", i -> Std.string(getFloat(i)), "1.5", "0", outside);
		reads("Float read as Dynamic", i -> Std.string(getFloatAsDynamic(i)), "1.5", "0", outside);
		reads("Float32 read", i -> Std.string(getSingle(i)), "1.5", "0", outside);
		reads("Bool read", i -> Std.string(getBool(i)), "true", "false", outside);
		reads("UInt8 read", i -> Std.string(getByte(i)), "1", "0", outside);
		reads("Bytes.fastGet", i -> Std.string(getFast(i)), "1", "0", outside);
		reads("String read", i -> Std.string(getString(i)), "in", "null", outside);
		reads("String read as Dynamic", i -> Std.string(getStringAsDynamic(i)), "in", "null", outside);
		reads("object read", i -> name(getItem(i)), "in", "null", outside);
		reads("object read as Dynamic", i -> name(getItemAsDynamic(i)), "in", "null", outside);
		writes("Int write", i -> Std.string(setInt(i)), i -> Std.string(getInt(i)), "7", outside);
		writes("Float write", i -> Std.string(setFloat(i)), i -> Std.string(getFloat(i)), "7.5", outside);
		writes("Float32 write", i -> Std.string(setSingle(i)), i -> Std.string(getSingle(i)), "7.5", outside);
		writes("Bool write", i -> Std.string(setBool(i)), i -> Std.string(getBool(i)), "false", outside);
		writes("UInt8 write", i -> Std.string(setByte(i)), i -> Std.string(getByte(i)), "7", outside);
		writes("String write", setString, getString, "set", outside);
		writes("object write", i -> name(setItem(i)), i -> name(getItem(i)), "set", outside);
		writes("writes as statements", setAll, i -> Std.string(getInt(i)), "7", outside);
		writes("Int += and ++", addInt, i -> Std.string(getInt(i)), "7", outside);
	}

	static function at<T>(vector:Vector<T>, i:Int):T
		return vector[i];

	static function put<T>(vector:Vector<T>, i:Int, value:T):T
		return vector[i] = value;

	// A vector of the script's own, through a type parameter as well
	static function own<T>(name:String, vector:Vector<T>, value:T, zero:Null<T>) {
		var before = vector.toArray().toString();
		var length = vector.length;
		var wrong = [];
		for (i in near.concat(far)) {
			var read:Null<T> = at(vector, i);
			var given = put(vector, i, value);
			// A vector of any type gives null where a typed one gives its zero
			if ((read != null && read != zero) || given != value || vector.length != length || vector.toArray().toString() != before)
				wrong.push('$i $read $given ${vector.length}');
		}
		report('own $name', wrong);
	}

	static function ownDynamic() {
		var vector = new Vector<Dynamic>(4);
		// Under the JIT a write to an element that was null threw
		vector[0] = 1;
		vector[1] = 2.5;
		vector[2] = true;
		vector[3] = "last";
		var read:Dynamic = vector[4];
		var given:Dynamic = vector[4] = 5;
		vector[5] = 1.5;
		vector[6] = "six";
		vector[7] = {seven: 7};
		vector[8] = true;
		vector[-1] = 5;
		Sys.println('own Dynamic by index: outside $read, given $given, ${vector.toArray()}');
	}

	static function shrink(vector:Vector<Int>):Int {
		vector.toData().resize(4);
		return 5;
	}

	// The position is checked once the value is there: running it can shrink the array
	static function shrunk() {
		var vector = new Vector<Int>(8);
		var position = 6;
		vector[position] = shrink(vector);
		var length = vector.length;
		vector.toData().resize(8);
		Sys.println('shrunk by the value: length $length, element ${vector[position]}');
	}

	static function main() {
		checkAll(near);
		own("Int", Vector.fromArrayCopy([1, 2, 3, 4]), 5, 0);
		own("Float", Vector.fromArrayCopy([1.5, 2.5, 3.5, 4.5]), 5.5, 0);
		own("Bool", Vector.fromArrayCopy([true, true, true, true]), true, false);
		own("String", Vector.fromArrayCopy(["a", "b", "c", "d"]), "e", null);
		own("Dynamic", Vector.fromArrayCopy(([1, "b", 2.5, null] : Array<Dynamic>)), 5, null);
		ownDynamic();
		shrunk();
		Sys.println("far out");
		checkAll(far);
	}
}
