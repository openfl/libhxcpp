/** a[i] op= value on an Array<Dynamic>, where a[i] is null or past the end **/
class Script {
	static function show(name:String, make:Array<Dynamic>->Void) {
		var list:Array<Dynamic> = [null, "s"];
		Sys.println(name + " " + (try {
			make(list);
			Std.string(list);
		} catch (e:Dynamic) "threw " + e));
	}

	static function main() {
		show("+= String", a -> a[0] += "x");
		show("+= past the end", a -> a[2] += "x");
		show("*=", a -> a[0] *= 2);
		show("-=", a -> a[0] -= 2);
		show("/=", a -> a[0] /= 2);
		show("&=", a -> a[0] &= 2);
		show("|=", a -> a[0] |= 2);
		show("^=", a -> a[0] ^= 2);
		show("<<=", a -> a[0] <<= 2);
		show(">>=", a -> a[0] >>= 2);
		show(">>>=", a -> a[0] >>>= 2);
		show("|= past the end", a -> a[3] |= 2);
		show("++", a -> a[0]++);
	}
}
