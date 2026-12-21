// A caught object, and the locals of the 32 frames above the catch, survive
// full collections run inside the catch, with new objects allocated between
// them. Each payload holds a String and a 4 KB Bytes, so one that was freed
// and its memory reused reads back wrong.
class Payload {
	public var id:Int;
	public var label:String;
	public var bytes:haxe.io.Bytes;

	public function new(id:Int) {
		this.id = id;
		label = "payload-é-" + id;
		bytes = haxe.io.Bytes.alloc(4096);
		bytes.fill(0, bytes.length, id & 255);
	}

	public function intact():Bool {
		return label == "payload-é-" + id && bytes.length == 4096 && bytes.get(0) == (id & 255) && bytes.get(2048) == (id & 255)
			&& bytes.get(4095) == (id & 255);
	}
}

class Main {
	static var correct = true;

	static function recurse(depth:Int):Void {
		var held = new Payload(depth);
		if (depth == 0) {
			try {
				throw new Payload(73);
			} catch (value:Payload) {
				cpp.vm.Gc.run(true);
				// Fills the memory a freed payload would have left
				var garbage = [for (i in 0...512) new Payload(i)];
				cpp.vm.Gc.run(true);
				if (!value.intact() || value.id != 73 || !garbage[511].intact())
					correct = false;
			}
		} else
			recurse(depth - 1);
		if (!held.intact() || held.id != depth)
			correct = false;
	}

	static function main() {
		for (i in 0...8)
			recurse(32);
		Sys.println("exception payload and caller locals survive collection: " + correct);
	}
}
