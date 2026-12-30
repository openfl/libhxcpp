// A host class whose fields hold arrays
class Holder {
	public var any:Array<Dynamic>;
	public var rows:Array<Array<Int>>;
	public var ints:Array<Int>;
	public var plain:Dynamic;
	public static var shared:Array<Dynamic>;

	public function new() {}

	public function tell():String {
		return (any == null ? "null" : any.length + " " + any.join("/")) + ", " + (ints == null ? "null" : ints.length + " " + ints.join("/"))
			+ ", " + (rows == null ? "null" : rows.length + " " + [for (r in rows) r == null ? "null" : r.join("/")].join(";"));
	}

	public static function tellShared():String
		return shared == null ? "null" : shared.length + " " + shared.join("/");

	public static function sum(list:Array<Int>):Int {
		var n = 0;
		for (i in list)
			n += i;
		return n;
	}

	public static function first(list:Array<Dynamic>):Dynamic
		return list[0];
}
