class Holder {
	public var any:Dynamic;

	public function new() {}
}

/** A null in a Dynamic and a number: 0 and the number where Haxe knows the number, as in compiled code **/
class Script {
	static var shared:Dynamic;

	static function dynamicOf(v:Dynamic):Dynamic {
		return v;
	}

	static function count():Int {
		return 9;
	}

	static function show(name:String, v:Dynamic) {
		Sys.println(name + " " + v + " " + Std.isOfType(v, Float));
	}

	static function added(n:Int, f:Float) {
		var h = new Holder(), none:Dynamic = null, list:Array<Dynamic> = [null, "s"], o:Dynamic = {there: null}, any:Dynamic = list;
		show("local", none + n);
		show("field", h.any + 2.5);
		show("static", shared + f);
		show("item", list[0] + n);
		show("past the end", list[7] + n);
		show("field by name", o.there + n);
		show("missing field", o.missing + f);
		show("item by index", any[0] + n);
		show("call", none + count());
		show("on the right", n + none);
		show("float on the right", f + none);
		var i:Int = none + n, d:Float = none + f, s = "" + (none + n);
		Sys.println('typed $i $d $s');
	}

	static function assigned(n:Int, f:Float) {
		var h = new Holder(), none:Dynamic = null, list:Array<Dynamic> = [null, "s"], o:Dynamic = {there: null}, any:Dynamic = [dynamicOf(null), "s"];
		show("local +=", none += n);
		show("field +=", h.any += 2.5);
		show("static +=", shared += f);
		show("item +=", list[0] += n);
		show("past the end +=", list[3] += n);
		show("field by name +=", o.there += n);
		show("missing field +=", o.missing += f);
		show("item by index +=", any[0] += n);
		none += n;
		h.any += n;
		shared += n;
		list[0] += n;
		o.there += n;
		o.missing += n;
		any[0] += n;
		Sys.println('twice $none ${h.any} $shared $list ${o.there} ${o.missing} $any');
	}

	static function others(n:Int, f:Float) {
		var yes:Dynamic = true, list:Dynamic = [1, 2], holder:Dynamic = new Holder(), o:Dynamic = {flag: dynamicOf(true), list: [1]};
		show("a Bool", yes + n);
		show("a Bool on the right", n + yes);
		show("a list", list + n);
		show("an object", f + holder);
		o.flag += n;
		o.list += n;
		yes += f;
		Sys.println('others ${o.flag} ${o.list} $yes');
	}

	static function texts(n:Int) {
		var none:Dynamic = null, text:Dynamic = "t", o:Dynamic = {};
		show("null and a text", none + "x");
		show("a text and a number", text + n);
		show("a number and a text", n + text);
		show("null and a Bool", none + dynamicOf(true));
		show("two Dynamics", none + dynamicOf(5));
		show("a Bool and a Dynamic", dynamicOf(true) + dynamicOf(5));
		o.text += "x";
		show("missing field += text", o.text);
	}

	static function main() {
		added(5, 0.5);
		assigned(5, 0.5);
		others(5, 0.5);
		texts(5);
	}
}
