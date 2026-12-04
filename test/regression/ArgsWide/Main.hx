import sys.io.Process;

using StringTools;

// Starts itself with arguments and checks that Sys.args() gives them back.
// On Windows main's arguments are in the ANSI code page: a letter of that
// code page came back as U+FFFD, its byte read as UTF-8, and a letter outside
// it as "?", lost before the program started.
class Main {
	// Each argument as the code units of its String, so nothing here depends
	// on how a pipe encodes text
	static function codes(args:Array<String>):String {
		return [for (arg in args) "[" + [for (i in 0...arg.length) arg.charCodeAt(i).hex(4)].join(" ") + "]"].join(" ");
	}

	static function check(what:String, args:Array<String>) {
		var p = new Process(Sys.programPath(), ["--child"].concat(args));
		var seen = p.stdout.readAll().toString().trim();
		var code = p.exitCode();
		p.close();
		var expected = codes(args);
		if (code != 0)
			Sys.stderr().writeString('$what: exit code $code\n');
		if (seen != expected)
			Sys.stderr().writeString('$what: sent $expected, got $seen\n');
		Sys.println('$what: ${code == 0 && seen == expected}');
	}

	// A command line as written, which Process does not quote again. Only
	// Windows hands a program its command line whole, to split by rules of
	// its own, so only there is anything to check
	static function checkLine(what:String, tail:String, expected:Array<String>) {
		var ok = true;
		if (Sys.systemName() == "Windows") {
			var p = new Process('"${Sys.programPath()}" --child $tail');
			var seen = p.stdout.readAll().toString().trim();
			var code = p.exitCode();
			p.close();
			ok = code == 0 && seen == codes(expected);
			if (!ok)
				Sys.stderr().writeString('$what: wanted ${codes(expected)}, got $seen, exit code $code\n');
		}
		Sys.println('$what: $ok');
	}

	static function main() {
		var args = Sys.args();
		if (args[0] == "--child") {
			Sys.println(codes(args.slice(1)));
			return;
		}

		check("ASCII arguments", ["a", "-b", "c d"]);
		// e acute, which the Western code pages hold
		check("a letter of the ANSI code page", ["caf\u00E9"]);
		// Japanese, Russian and Greek: no one code page holds all three
		check("letters of other code pages", ["\u65E5\u672C", "\u043F\u0440\u0438\u0432\u0435\u0442", "\u03B1\u03B2"]);
		check("a character above U+FFFF", ["\u{1F600}"]);
		check("a space beside such a letter", ["\u00E9 \u65E5"]);
		check("a quote beside such a letter", ["\u00E9\"\u65E5"]);
		check("a backslash before a quote", ["\u00E9\\\"\u65E5"]);
		check("a last backslash", ["\u65E5\\", "\u00E9"]);
		check("a space and a last backslash", ["\u00E9 \u65E5\\", "a"]);
		check("an empty argument among them", ["\u00E9", "", "\u65E5"]);
		check("an argument that starts with #", ["#\u00E9", "\u65E5"]);
		// A full width quote and an ideographic space: the code page's nearest
		// characters are a quote, which ended the argument early, and a space
		check("a letter whose nearest ANSI character is a quote", ["a\uFF02 b", "c"]);
		check("a letter whose nearest ANSI character is a space", ["a\u3000b", "c"]);

		// The C runtime's rules for a command line, which hold for one it
		// cannot split itself because the ANSI code page lacks a letter of it
		checkLine("two quotes inside quotes are one quote", '"\u65E5""\u672C" a', ["\u65E5\"\u672C", "a"]);
		checkLine("two backslashes and a quote are a backslash", '\u65E5\\\\"\u672C a"', ["\u65E5\\\u672C a"]);
		checkLine("three backslashes and a quote are a backslash and a quote", '\u65E5\\\\\\"\u672C a', ["\u65E5\\\"\u672C", "a"]);
		checkLine("backslashes before a letter are themselves", '\u65E5\\\\\u672C', ["\u65E5\\\\\u672C"]);
		checkLine("a tab ends an argument", '\u65E5\t\u672C', ["\u65E5", "\u672C"]);
		checkLine("a quote left open takes the rest", '"\u65E5 \u672C', ["\u65E5 \u672C"]);
	}
}
