// The same cases as Compiled in Main.hx, run as a script
class Script {
	static function main() {
		var box = HostBox.make(5);
		var sum = 0.0;
		for (round in 0...3)
			for (i in 0...box.length) {
				box[i] = box[i] * 2 + round;
				sum += box[i];
			}
		Sys.println('length and elements ${box.length} $sum ${box[0]} ${box[4]}');
		Sys.println('String and Bool ${box.label("n", false)} ${box.label("n", true)} ${box.isLong()}');
		var loose:Array<Dynamic> = [1, 2, 3];
		Sys.println('arrays ${box.sumInts([1, 2, 3, 400])} ${box.sumInts([])} ${box.sumInts(cast loose)}');
		var picked:Array<Dynamic> = [box.pick(1), box.pick(1000), box.pick(2.5), box.pick("s"), box.pick(true), box.pick(null), box.pick([7])];
		Sys.println('Dynamic $picked');
		Sys.println('optional ${box.maybe()} ${box.maybe(7)} ${box.maybe(null)}');
		Sys.println('Float32 ${box.single(1.25)} ${box.single(3)}');
		Sys.println('six ${box.six(1, 2.5, "c", true, -5, 0.125)}');
		Sys.println('Int64 ${box.twice(haxe.Int64.make(1, 2))} ${box.twice(haxe.Int64.ofInt(-21))}');
		var caught = [];
		for (k in 0...4)
			try {
				caught.push(Std.string(box.fail(k)));
			} catch (e:String) {
				caught.push(e);
			}
		Sys.println('throws $caught');
		box.clear();
		Sys.println('Void ${box[0]} ${box[3]} ${box.length}');
		var many = 0;
		var other = HostBox.make(1000);
		for (i in 0...20000) {
			var slot = i % other.length;
			other[slot] = other[slot] * 0.5 + (i & 255);
			many += Std.int(other[slot]);
		}
		Sys.println('many calls $many');
	}
}
