class Holder {
	public var flag:Bool = true;
	public var any:Dynamic;

	public function new() {}
}

/** What a Bool is where a Dynamic or a String is wanted: an assignment used as a value, a compare, a variable **/
class Script {
	static var shared:Bool = true;

	static function dynamicOf(v:Dynamic):Dynamic {
		return v;
	}

	static function textOf(s:String):String {
		return s + ">";
	}

	static function positive(n:Int):Bool {
		return n > 0;
	}

	static function show(name:String, v:Dynamic) {
		Sys.println(name + " " + v + " " + Std.isOfType(v, Bool));
	}

	static function assignments() {
		var h = new Holder(), local = true, list = [true, true];
		show("field", h.flag = false);
		show("local", local = false);
		show("static", shared = false);
		show("item", list[0] = false);
		h.any = h.flag = true;
		show("chained to a Dynamic field", h.any);
		var d:Dynamic = local = true;
		show("chained to a Dynamic local", d);
		var o:Dynamic = {};
		o.set = shared = true;
		show("chained to a field by name", o.set);
		var items:Array<Dynamic> = [local = false, h.flag = false];
		items.push(shared = true);
		show("list", items.join(","));
		Sys.println("text " + (h.flag = false) + (local = true) + (shared = false) + (list[1] = true));
		var count = 0;
		if (h.flag = true)
			count++;
		if (local = false)
			count++;
		Sys.println("condition " + count);
	}

	static function texts(n:Int) {
		var h = new Holder(), local = false, list = [true, false];
		var a:String = (true : Dynamic), b:String = (h.flag : Dynamic), c:String = (local : Dynamic), d:String = (list[0] : Dynamic);
		Sys.println('variables $a $b $c $d');
		a = (n > 0 : Dynamic);
		b = (!h.flag : Dynamic);
		c = (n > 0 && local : Dynamic);
		d = (h.any == null : Dynamic);
		Sys.println('operators $a $b $c $d');
		a = ((h.flag = false) : Dynamic);
		b = ((local = true) : Dynamic);
		Sys.println('assignments $a $b');
		Sys.println("arguments " + textOf((positive(n) : Dynamic)) + textOf((n > 0 : Dynamic)) + textOf((local : Dynamic)) + textOf((false : Dynamic)));
		var texts = ["x"];
		texts.push((n > 0 : Dynamic));
		texts[2] = (local : Dynamic);
		Sys.println("list " + texts);
		Sys.println("equal " + ((local : Dynamic) == "true") + " " + ((n < 0 : Dynamic) == "false"));
	}

	static function main() {
		assignments();
		texts(1);
	}
}
