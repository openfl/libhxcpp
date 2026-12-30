enum CompiledHolder {
	Empty;
	Held(value:Dynamic);
	Both(a:CompiledHolder, b:CompiledHolder);
}

/** Every pair of values, each held by an enum value of its own **/
class Compiled {
	public static function main() {
		Sys.println("compiled");
		var values:Array<Dynamic> = [null, 0, 1, 2.5, true, false, "", "0", "true", [1], {x: 1}, Empty, Held(1), Held(null), Both(Empty, Held(null))];
		var others:Array<Dynamic> = [null, 0, 1, 2.5, true, false, "", "0", "true", [1], {x: 1}, Empty, Held(1), Held(null), Both(Empty, Held(null))];
		for (i in 0...values.length)
			Sys.println(i + ": " + [
				for (j in 0...others.length) {
					var x = Held(values[i]), y = Held(others[j]);
					(Type.enumEq(x, y) ? "=" : ".") + ([x].indexOf(y) == 0 ? "=" : ".");
				}
			].join(" "));
	}
}
