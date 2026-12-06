// Haxe 4 writes a call through a function value to cppia as a CALL with no
// result type, so an operator around it saw a Dynamic. A compiler can say each
// one's result type in the module's __cppia_call_types resource, as hxc does
// unless -D no-cppia-call-types: "1 <count> <type id>...", the CALLs in the
// order it wrote them. The runtime gives each call that type, Int, Float, Bool or String,
// and the operators around it work on that type, as compiled code's do.
// A module without the resource, or with one whose count is not its calls', runs
// as before, and so does one built with it on a runtime that does not know it,
// which carries it as data. A closure that gives something else, which only an
// unsafe cast allows, has its result converted to the call's type, as generated
// C++ converts a Dynamic to the type it is assigned to.
// The modules are built by Haxe, script.cppia and unsafe.cppia with a
// placeholder for the resource, which CallTypes fills as hxc would. The build
// passes -D no-cppia-call-types, so that hxc, if it builds them, writes them as
// Haxe does and keeps the placeholder. The same cases run compiled into the host, then as scripts with the JIT off and on, and
// print the same lines each time.
import haxe.io.Bytes;
import haxe.io.Path;
import sys.io.File;

// One letter for each CALL of Script.hx and Unsafe.hx, in order: i Int, f Float,
// b Bool, s String
final SCRIPT_CALLS = "fibfibfibfibfibiss";
final UNSAFE_CALLS = "iiiibbfsiiiib";

function main() {
	Sys.println("-- compiled");
	Compiled.run();
	Sys.println("-- compiled, unsafe casts");
	Compiled.unsafe();
	var dir = Path.directory(Sys.programPath());
	var script = File.getBytes(Path.join([dir, "script.cppia"]));
	var stock = File.getBytes(Path.join([dir, "stock.cppia"]));
	var unsafe = File.getBytes(Path.join([dir, "unsafe.cppia"]));
	for (jit in [false, true]) {
		var mode = jit ? "JIT on" : "JIT off";
		cpp.cppia.Host.enableJit(jit);
		runModule('-- script, typed, $mode', CallTypes.write(script, SCRIPT_CALLS));
		runModule('-- script, no resource, $mode', stock);
		// Each type one call early, as a count one short of the calls says
		runModule('-- script, a count that is not the calls\', $mode', CallTypes.write(script, SCRIPT_CALLS.substr(1)));
		runModule('-- script, a resource this runtime does not know, $mode', CallTypes.rename(CallTypes.write(script, SCRIPT_CALLS)));
		runModule('-- script, unsafe casts, $mode', CallTypes.write(unsafe, UNSAFE_CALLS));
	}
}

function runModule(title:String, module:Bytes) {
	Sys.println(title);
	try {
		var loaded = cpp.cppia.Module.fromData(module.getData());
		loaded.boot();
		loaded.run();
	} catch (e:Dynamic) {
		Sys.println("error: " + e);
	}
}

// Writes a __cppia_call_types resource into a module that Haxe built with a
// placeholder for it, as its only resource, the last bytes of the module
class CallTypes {
	public static inline var NAME = "__cppia_call_types";
	public static inline var PLACEHOLDER = 200;

	static function typeName(kind:String):String {
		return switch (kind) {
			case "i": "int";
			case "f": "Float";
			case "b": "bool";
			case "s": "String";
			case _: throw 'unknown kind $kind';
		}
	}

	public static function write(module:Bytes, kinds:String):Bytes {
		var names = [for (i in 0...kinds.length) typeName(kinds.charAt(i))];
		var typed = withTypes(module, names);
		var text = "1 " + kinds.length;
		for (name in names)
			text += " " + typed.ids[name];
		var data = typed.module;
		for (i in data.length - PLACEHOLDER...data.length)
			if (data.get(i) != " ".code)
				throw "no placeholder at the end of the module";
		if (text.length > PLACEHOLDER)
			throw "the resource does not fit the placeholder";
		data.blit(data.length - PLACEHOLDER, Bytes.ofString(StringTools.rpad(text, " ", PLACEHOLDER)), 0, PLACEHOLDER);
		return data;
	}

	// The resource under another name of the same length, which no runtime reads
	public static function rename(module:Bytes):Bytes {
		var header = Header.read(module);
		var at = header.strings.indexOf(NAME);
		if (at < 0)
			throw "no resource name";
		var copy = module.sub(0, module.length);
		copy.set(header.stringAt[at] + NAME.length - 1, "z".code);
		return copy;
	}

	// The module with each of names in its type table, added at its end where it is
	// not, as hxc adds them, and the id of each
	static function withTypes(module:Bytes, names:Array<String>):{module:Bytes, ids:Map<String, Int>} {
		var header = Header.read(module);
		var ids = new Map<String, Int>();
		var added = [];
		for (i in 0...header.types.length)
			if (!ids.exists(header.types[i]))
				ids[header.types[i]] = i;
		for (name in names)
			if (!ids.exists(name)) {
				ids[name] = header.types.length + added.length;
				added.push(name);
			}
		if (added.length == 0)
			return {module: module.sub(0, module.length), ids: ids};
		var out = new haxe.io.BytesBuffer();
		out.addBytes(module, 0, header.typeCountStart);
		out.addString(Std.string(header.types.length + added.length));
		out.addBytes(module, header.typeCountEnd, header.typesEnd - header.typeCountEnd);
		for (name in added)
			out.addString("\n" + name.length + " " + name);
		out.addBytes(module, header.typesEnd, module.length - header.typesEnd);
		return {module: out.getBytes(), ids: ids};
	}
}

// A cppia module's header: its magic, then its strings and its types, each a
// count and that many "<length> <bytes>"
class Header {
	public var strings:Array<String> = [];
	public var stringAt:Array<Int> = [];
	public var types:Array<String> = [];
	public var typeCountStart = 0;
	public var typeCountEnd = 0;
	public var typesEnd = 0;

	function new() {}

	public static function read(module:Bytes):Header {
		var header = new Header();
		var pos = 0;
		function skipSpace()
			while (module.get(pos) <= 32)
				pos++;
		function int():Int {
			skipSpace();
			var value = 0;
			while (module.get(pos) > 32)
				value = value * 10 + module.get(pos++) - "0".code;
			return value;
		}
		function string(at:Array<Int>):String {
			var length = int();
			pos++;
			if (at != null)
				at.push(pos);
			var s = module.getString(pos, length);
			pos += length;
			return s;
		}
		skipSpace();
		while (module.get(pos) > 32)
			pos++;
		for (i in 0...int())
			header.strings.push(string(header.stringAt));
		skipSpace();
		header.typeCountStart = pos;
		var typeCount = int();
		header.typeCountEnd = pos;
		for (i in 0...typeCount)
			header.types.push(string(null));
		header.typesEnd = pos;
		return header;
	}
}

// The same cases as Script.hx and Unsafe.hx, compiled into the host
class Compiled {
	public static function run() {
		var k = 3;
		var n_i:Void->Int = () -> k * 5;
		var i_i:Int->Int = x -> x * k + 1;
		var f_i:Float->Int = x -> Std.int(x * 4);
		var b_i:Bool->Int = b -> b ? k : -k;
		var if_i:(Int, Float) -> Int = (a, x) -> a + Std.int(x);
		var ifb_i:(Int, Float, Bool) -> Int = (a, x, b) -> b ? a + Std.int(x * 2) : a;
		var n_f:Void->Float = () -> k * 0.5;
		var i_f:Int->Float = x -> x * 0.25;
		var f_f:Float->Float = x -> x * 0.5 + 0.25;
		var b_f:Bool->Float = b -> b ? 0.75 : -0.75;
		var fb_f:(Float, Bool) -> Float = (x, b) -> b ? x * 2 : x;
		var n_b:Void->Bool = () -> k > 2;
		var i_b:Int->Bool = x -> x > k;
		var f_b:Float->Bool = x -> x < 1.5;
		var b_b:Bool->Bool = b -> !b;
		var bi_b:(Bool, Int) -> Bool = (b, x) -> b && x > k;
		var i_s:Int->String = x -> x > 0 ? "s" + x : null;

		Sys.println("Void->Float " + n_f() * 0.5);
		Sys.println("Void->Int " + (n_i() + 1));
		Sys.println("Void->Bool " + !n_b());
		Sys.println("Int->Float " + (i_f(7) + 0.25));
		Sys.println("Int->Int " + i_i(4) * 2);
		Sys.println("Int->Bool " + (i_b(5) && true));
		Sys.println("Float->Float " + f_f(2.5) / 2);
		Sys.println("Float->Int " + (f_i(1.75) - 1));
		Sys.println("Float->Bool " + (f_b(1.0) ? 1 : 0));
		Sys.println("Bool->Float " + b_f(true) * 4);
		Sys.println("Bool->Int " + (b_i(false) + 10));
		Sys.println("Bool->Bool " + (b_b(false) == true));
		Sys.println("(Float, Bool)->Float " + (fb_f(0.75, true) + 1));
		Sys.println("(Int, Float)->Int " + if_i(3, 2.5) * 3);
		Sys.println("(Bool, Int)->Bool " + (bi_b(true, 4) ? "yes" : "no"));
		Sys.println("(Int, Float, Bool)->Int " + (ifb_i(2, 1.5, true) % 4));
		Sys.println("Int->String " + (i_s(3) + "!"));
		Sys.println("Int->String null " + (i_s(-1) + "!"));
	}

	// Haxe 4.3.7's C++ uses such a result as a Dynamic where it is an operand,
	// so these convert it first, as it is converted where it is assigned
	public static function unsafe() {
		var half:Void->Int = cast (() -> 2.5);
		var five:Void->Bool = cast (() -> 5);
		var whole:Void->Float = cast (() -> 3);
		var number:Void->String = cast (() -> 42);
		var takesFloat:Int->Int = cast ((x:Float) -> x * 0.5);
		var none:Void->Int = cast (() -> null);

		var h:Int = half();
		Sys.println("Float as Int, + " + (h + 1));
		h = half();
		Sys.println("Float as Int, * " + h * 4);
		h = half();
		Sys.println("Float as Int, % " + h % 2);
		h = half();
		Sys.println("Float as Int, < " + (h < 2.25));
		var b:Bool = five();
		Sys.println("Int as Bool, == " + (b == true));
		b = five();
		Sys.println("Int as Bool, ?: " + (b ? "yes" : "no"));
		var w:Float = whole();
		Sys.println("Int as Float " + w * 0.5);
		var s:String = number();
		Sys.println("Int as String " + (s + "!"));
		var t:Int = takesFloat(3);
		Sys.println("Float argument and result as Int " + (t + 1));
		var n:Int = none();
		Sys.println("null as Int " + (n + 1));
		h = half();
		Sys.println("Float as Int, / " + h / 2);
		h = half();
		Sys.println("Float as Int, as a String " + h);
		// Haxe writes String + Bool as Std.string of the Bool, which takes a Dynamic,
		// so it gets the closure's own result, here and in a script
		Sys.println("Int as Bool, as a String " + five());
	}
}
