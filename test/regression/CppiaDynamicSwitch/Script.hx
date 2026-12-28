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
	}

	static function main() run();
}
