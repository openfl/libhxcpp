// Writes at the end of an array laid over storage that is not its own. It has no
// room to grow in, so a write past its end moves it to storage of its own first
class Views {
	static function step(what:String, write:Void->Void, view:Void->Dynamic) {
		Arrays.reset();
		write();
		Sys.println('    $what: ${view()}, ${Arrays.changed()} changed in the storage, ${Arrays.intact() ? "none" : "some"} around it');
	}

	// "other" differs from what the array holds. Past the end goes what it holds,
	// which differs from what is there
	@:generic
	static function check<T>(name:String, a:Array<T>, other:T) {
		Sys.println('  $name');
		step("the last element", () -> a[3] = other, () -> a);
		step("one past the end", () -> a[4] = a[0], () -> a);
		step("further out", () -> a[6] = a[0], () -> a);
		step("further out with __set", () -> untyped a.__set(6, a[0]), () -> a);
		step("push", () -> a.push(a[0]), () -> a);
		step("pop and push", () -> {
			a.pop();
			a.push(a[0]);
		}, () -> a);
	}

	static function main() {
		check("ints", Arrays.ints, 5);
		check("floats", Arrays.floats, 5.5);
		check("singles", Arrays.singles, (5.5 : cpp.Float32));
		check("bools", Arrays.bools, true);
		check("strings", Arrays.strings, "other");
		check("items", Arrays.items, new Arrays.Item("other"));
	}
}
