enum Hue {
	Red;
	Mix(a:Int, b:Dynamic);
}

class Holder {
	public var text:String = "t";
	public var number:Float = 1.5;
	public var whole:Int = 3;

	public function new() {}
}

/** An enum value in a Dynamic, taken where a String, a Float, an Int or a Bool is wanted **/
class Script {
	static var staticText:String;

	static function takesText(s:String):String {
		return s + ">";
	}

	static function takesNumber(f:Float):Float {
		return f + 1;
	}

	static function takesWhole(i:Int):Int {
		return i + 1;
	}

	static function takesBool(b:Bool):String {
		return b ? "yes" : "no";
	}

	static function numbers(one:Int) {
		var f:Float = (Red : Dynamic);
		var g:Float = (Mix(2, "m") : Dynamic);
		var i:Int = (Red : Dynamic);
		var j:Int = (Mix(2, "m") : Dynamic);
		Sys.println('locals $f $g $i $j');
		Sys.println("product " + 2.5 * (Red : Dynamic) + " " + 2.5 * (Mix(2, "m") : Dynamic));
		var list = [0.5];
		list.push((Red : Dynamic));
		list[2] = (Mix(2, "m") : Dynamic);
		Sys.println("list " + list);
		var h = new Holder();
		h.number = (Red : Dynamic);
		h.whole = (Mix(2, "m") : Dynamic);
		Sys.println("fields " + h.number + " " + h.whole);
		Sys.println("arguments " + takesNumber((Red : Dynamic)) + " " + takesWhole((Mix(2, "m") : Dynamic)));
		Sys.println("bool " + takesBool((Red : Dynamic)) + " " + takesBool((Mix(2, "m") : Dynamic)) + " " + ((Red : Dynamic) ? "yes" : "no"));
		Sys.println("chosen " + takesWhole(one > 0 ? (Mix(2, "m") : Dynamic) : (Red : Dynamic)));
	}

	static function texts(one:Int) {
		var s = "<";
		s += (one > 0 ? (Mix(2, "m") : Dynamic) : (Red : Dynamic));
		Sys.println("appended " + s);
		s = (Red : Dynamic);
		var t:String = (Mix(2, "m") : Dynamic);
		Sys.println('locals $s $t');
		Sys.println("equal " + ((Red : Dynamic) == "<") + " " + ((Mix(2, "m") : Dynamic) == "Mix(2,m)"));
		var list = ["x"];
		list.push((Red : Dynamic));
		list[2] = (Mix(2, "m") : Dynamic);
		Sys.println("list " + list);
		var h = new Holder();
		h.text = (Mix(2, "m") : Dynamic);
		staticText = (Red : Dynamic);
		Sys.println("fields " + h.text + " " + staticText);
		Sys.println("arguments " + takesText((Red : Dynamic)) + " " + takesText((Mix(2, "m") : Dynamic)));
		Sys.println("caught " + (try (throw 1) catch (e:Dynamic) (Red : Dynamic)));
		var log = "";
		var f = function(p:Int) {
			list[p] = "y";
			return (Mix(p, "m") : Dynamic);
		};
		log += f(1);
		Sys.println("returned " + log);
	}

	static function main() {
		numbers(1);
		texts(1);
		for (i in 0...2000) {
			var s:String = (Mix(i, "m") : Dynamic);
			if (s != "Mix(" + i + ",m)")
				throw "wrong text " + s;
		}
		Sys.println("done");
	}
}
