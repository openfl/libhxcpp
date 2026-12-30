/** += with a Bool on a field found by its name **/
class Script {
	static function any(v:Dynamic):Dynamic {
		return v;
	}

	static function main() {
		var o:Dynamic = {text: "s", other: "t"};
		o.text += true;
		o.other += any(false);
		Sys.println(o.text + " " + o.other);
		o.text += false;
		Sys.println(o.text);
		var got:String = (o.other += true);
		Sys.println(got);
		o.text += 1;
		o.text += 2.5;
		o.text += "x";
		Sys.println(o.text);
	}
}
