// The cases CppiaJitConstantModulo runs, as Main.hx's Compiled has them
class Script {
	static function main() {
		var xs = [0, 1, -1, 7, -7, 999, -999, 1000, -1000, 123456789, -123456789, 2147483647, -2147483647 - 1];
		for (x in xs)
			Sys.println(x + ": " + [x % 1, x % 2, x % 3, x % 7, x % 1000, x % -3, x % -1000, x % 2147483647, x % (-2147483647 - 1), (x + 5) % 16].join(" "));
	}
}
