/**
	Matches over part of a subject that starts or ends inside a surrogate
	pair, as EReg.split, replace and map ask for after an empty match. PCRE2
	stepped over the whole pair: back past the start in the interpreter, which
	made split go backwards for ever, and past the end under the JIT, which
	RegexpSplitSurrogatePairJit builds this with. Without smart strings a
	String holds utf8, and the same went for its sequences of 2 to 4 bytes:
	RegexpSplitUtf8Character builds this so.
**/
class Main {
	static var failed = false;

	static function units(s:String):String {
		return s == null ? "null" : [for (i in 0...s.length) StringTools.hex(s.charCodeAt(i))].join(" ");
	}

	static function check(name:String, actual:String, expected:String) {
		if (actual != expected) {
			failed = true;
			Sys.println('$name: $actual, expected $expected');
		}
	}

	static function sub(r:EReg, s:String, pos:Int, len:Int):String {
		if (!r.matchSub(s, pos, len))
			return "no match";
		var p = r.matchedPos();
		check("matched(0) at " + p.pos, units(r.matched(0)), units(s.substr(p.pos, p.len)));
		return p.pos + "," + p.len;
	}

	static function main() {
		var emoji = "\u{1F600}";
		var s = 'a${emoji}b';

		// Every span of each subject: the match is inside it, and the pair cut
		// for one match is whole again for the next
		var subjects = [s, emoji, emoji + emoji, s.substr(2), s.substr(0, 2), 'a$emoji$emoji${s.substr(2)}b$emoji', "\u{E9}\u{20AC}b"];
		#if !hxcpp_smart_strings
		// Bytes that are not utf8: cut short, too long, a surrogate, past U+10FFFF
		for (bytes in ["61e282", "c08061", "e0808062", "eda08062", "f0808080", "f490808062", "ff62fe"])
			subjects.push(haxe.io.Bytes.ofHex(bytes).toString());
		#end
		var patterns = [
			"", ".", ".?", ".*", ".*?", ".+$", "(.?)b", ".?(?=.b)", ".*(?=.b)", "((.?)\\2)", "(.)?\\1", emoji, emoji + "?", '[$emoji]*', "[^b]*b?",
			"\\w*", "\\X", "\\X?(?=.b)", "(?<=.)", "(?<=" + emoji + ")", "\\b", "(?:.|" + emoji + ")*(?=.)", "(?=ab(?1))a|(\\K)", "(?=.(?1))|(\\K)",
		];
		for (pattern in patterns)
			for (options in ["", "ig", "s"]) {
				var r = new EReg(pattern, options);
				for (subject in subjects) {
					r.match(subject);
					var whole = try units(r.matched(0)) catch (e:Dynamic) "none";
					for (pos in 0...subject.length + 1)
						for (len in 0...subject.length - pos + 1) {
							if (r.matchSub(subject, pos, len)) {
								var p = r.matchedPos();
								if (p.pos < pos || p.len < 0 || p.pos + p.len > pos + len) {
									Sys.println('/$pattern/$options over $pos,$len of ${units(subject)} matched ${p.pos},${p.len}');
									Sys.exit(1);
								}
							}
							r.match(subject);
							check('/$pattern/$options again', try units(r.matched(0)) catch (e:Dynamic) "none", whole);
						}
				}
			}

		#if hxcpp_smart_strings
		// A half that the span cuts off is one character of its own
		check("backtrack to the start", sub(~/.?(?=.b)/, s, 2, -1), "2,0");
		check("second half", sub(~/./, s, 2, -1), "2,1");
		check("not the pair, from inside", sub(new EReg(emoji, ""), s, 2, -1), "no match");
		check("not the pair, behind", sub(new EReg('(?<=$emoji)', ""), s, 2, -1), "no match");
		check("the pair, behind", sub(new EReg('(?<=$emoji)', ""), s, 3, -1), "3,0");
		check("first half", sub(~/.*/, s, 0, 2), "0,2");
		check("to the end of the span", sub(~/a.$/, s, 0, 2), "0,2");
		check("not the pair, up to inside", sub(new EReg(emoji, ""), s, 0, 2), "no match");
		check("nothing", sub(~/.?/, s, 2, 0), "2,0");
		check("both halves cut", sub(~/.*/, emoji + emoji, 1, 2), "1,2");
		check("a lone half first", sub(~/.?(?=.b)/, s.substr(2), 0, -1), "0,0");

		// These never returned
		var again = ~/((.?)\2)/ig;
		check("split", again.split(s).map(units).join("|"), "|61|D83D|DE00|62|");
		check("replace", units(again.replace(s, "-")), "2D 61 2D D83D 2D DE00 2D 62 2D");
		check("map", units(again.map(s, _ -> "-")), "2D 61 2D D83D 2D DE00 2D 62");
		check("subject unchanged", units(s), "61 D83D DE00 62");
		#else
		// And so is each byte, and one that is not part of a character
		check("backtrack to the start", sub(~/.?(?=.b)/, s, 2, -1), "3,1");
		check("second byte", sub(~/./, s, 2, -1), "2,1");
		check("the other bytes", sub(~/.*/, s, 2, -1), "2,4");
		check("not the character, from inside", sub(new EReg(emoji, ""), s, 2, -1), "no match");
		check("not the character, behind", sub(new EReg('(?<=$emoji)', ""), s, 2, 3), "no match");
		check("the character, behind", sub(new EReg('(?<=$emoji)', ""), s, 5, -1), "5,0");
		check("up to inside", sub(~/a.*$/, s, 0, 3), "0,3");
		check("not the character, up to inside", sub(new EReg(emoji, ""), s, 0, 4), "no match");
		check("both ends inside", sub(~/.*/, s, 2, 2), "2,2");
		check("other bytes first", sub(~/.*/, s.substr(2), 0, -1), "0,4");

		var again = ~/((.?)\2)/ig;
		// All such bytes match as one and the same character, so \2 finds the
		// second and third alike
		check("split", again.split(s).map(units).join("|"), "|61|F0||80|62|");
		check("replace", units(again.replace(s, "-")), "2D 61 2D F0 2D 2D 80 2D 62 2D");
		check("map", units(again.map(s, _ -> "-")), "2D 61 2D F0 2D 2D 80 2D 62");
		var empty = ~/x*/g;
		check("split at each byte", empty.split(s).map(units).join("|"), "|61|F0|9F|98|80|62|");
		check("subject unchanged", units(s), "61 F0 9F 98 80 62");
		#end

		// \K in a lookahead's group: the start was after the end
		check("\\K", [for (part in new EReg("(?=ab(?1))|(\\K)", "g").split("abab")) part].join(""), "abab");
		if (failed)
			Sys.exit(1);
		Sys.println("matches stay inside their span");
	}
}
