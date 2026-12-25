#if macro
import haxe.macro.Context;
import haxe.macro.Expr;
#end

// One write to the length of what the define "target" names, as the define
// "write" gives it, and then what that lets the script reach
class LengthWrite {
	macro static function target():Expr
		return Context.parse(Context.definedValue("target"), Context.currentPos());

	macro static function write():Expr
		return Context.parse("untyped " + Context.definedValue("target") + ".length" + Context.definedValue("write"), Context.currentPos());

	#if !macro
	static function main() {
		write();
		var target = target();
		Sys.println('  length ${target.length}');
		#if text
		Sys.println('  read past the end: ${target.charCodeAt(Arrays.SIZE) != null}');
		#else
		Sys.println('  read past the end: ${target[Arrays.SIZE]}');
		target[Arrays.SIZE] = target[0];
		#end
	}
	#end
}
