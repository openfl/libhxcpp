// What pop gives for each kind of typed array, as a value of its element type
// and on an empty array: ArrayDrainStorage pops only Ints. #306 would change
// how a typed pop returns its value, so this pins what it returns first:
// -0.0, infinities and NaN, false against null, an Int64 past 32 bits, and a
// null element of an Array<Null<Int>>.
class Main {
	static function main() {
		var ints = [-2147483647, -1, 0, 255, 1000, 2147483647];
		var intsCorrect = true;
		for (expected in [2147483647, 1000, 255, 0, -1, -2147483647]) {
			var value:Int = ints.pop();
			if (value != expected)
				intsCorrect = false;
		}
		var emptyInt:Dynamic = ints.pop();
		Sys.println("integer pops preserve values and empty null: " + (intsCorrect && ints.length == 0 && emptyInt == null));

		var floats = [-0.0, Math.NEGATIVE_INFINITY, Math.POSITIVE_INFINITY, Math.NaN, 1234.5];
		var last:Float = floats.pop();
		var nan:Float = floats.pop();
		var positive:Float = floats.pop();
		var negative:Float = floats.pop();
		var zero:Float = floats.pop();
		var emptyFloat:Dynamic = floats.pop();
		Sys.println("float pops preserve special values and empty null: "
			+ (last == 1234.5 && Math.isNaN(nan) && positive == Math.POSITIVE_INFINITY && negative == Math.NEGATIVE_INFINITY
				&& 1.0 / zero == Math.NEGATIVE_INFINITY && emptyFloat == null));

		var bools = [false, true];
		var yes:Bool = bools.pop();
		var no:Bool = bools.pop();
		var emptyBool:Dynamic = bools.pop();
		Sys.println("boolean pops distinguish false from empty null: " + (yes && !no && emptyBool == null));

		var exact = haxe.Int64.make(0x200000, 1);
		var wide = [exact];
		var value:haxe.Int64 = wide.pop();
		var emptyWide:Dynamic = wide.pop();
		Sys.println("Int64 pops preserve precision and empty null: " + (haxe.Int64.compare(value, exact) == 0 && emptyWide == null));

		var nullable:Array<Null<Int>> = [null, 1000];
		var some:Null<Int> = nullable.pop();
		var none:Null<Int> = nullable.pop();
		var empty:Null<Int> = nullable.pop();
		Sys.println("nullable element and empty results remain null: " + (some == 1000 && none == null && empty == null));
	}
}
