// The switches of Compiled, whose enum the script uses as well
import Compiled.Tree;

class Script {
	static function values():Array<Dynamic>
		return [1, "1", 1.0, true, false, 0, "", null, [1], "a", 2.5, Leaf, Node(Leaf, 1), 2, "true", "2.5"];

	static function say(name:String, f:(v:Dynamic) -> String)
		Sys.println(name + ": " + [for (v in values()) f(v)].join(" "));

	public static function run() {
		say("numbers", (v:Dynamic) -> switch (v) { case 1: "one"; case 0: "zero"; case _: "-"; });
		say("floats", (v:Dynamic) -> switch (v) { case 2.5: "half"; case 1.0: "one"; case _: "-"; });
		say("bools", (v:Dynamic) -> switch (v) { case true: "yes"; case false: "no"; case _: "-"; });
		say("texts", (v:Dynamic) -> switch (v) { case "1": "one"; case "": "empty"; case "true": "yes"; case "[1]": "list"; case "null": "null"; case "Leaf": "leaf"; case _: "-"; });
		say("mixed", (v:Dynamic) -> switch (v) { case 1 | 2: "number"; case "1" | "a": "text"; case true: "yes"; case null: "null"; case _: "-"; });
		var leaf:Dynamic = Leaf, node:Dynamic = Node(Leaf, 1);
		say("enums", (v:Dynamic) -> v == leaf ? "leaf" : v == node ? "node" : "-");
		say("throwing", (v:Dynamic) -> {
			var bad:Dynamic = new Bad(v), s = "";
			// The value's own toString is called for a case that is a text, and may throw
			try { switch (bad) { case "1": s = "one"; case _: s = "other"; } } catch (e:Dynamic) s = "caught" + e;
			try s += "" + bad catch (e:Dynamic) s += "caught" + e;
			try s += named(bad) catch (e:Dynamic) s += "out" + e;
			s;
		});
		// Compiled code takes no case for one, though its == finds the two equal
		var long:Dynamic = haxe.Int64.ofInt(5);
		Sys.println("int64: " + (switch (long) { case "5": "text"; case 4: "four"; case 5: "five"; case _: "-"; }) + " " + (long == 5));
	}

	static function main() run();

	static function named(d:Dynamic):String return switch (d) { case "a" | "true": "named"; case _: "unnamed"; }
}

private class Bad {
	final v:Dynamic;
	public function new(v:Dynamic) this.v = v;
	public function toString():String { if (v == null || v == 2.5) throw "!"; return "" + v; }
}
