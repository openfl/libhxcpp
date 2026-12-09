// Every generated file includes hx/TypedCall.h, whose signature codes compared
// an argument's kind, an enumerator of one enum, with one of TypedCallKind. GCC
// warned of it with -Wenum-compare, which is on by default, once for every
// signature a file instantiated: 845,000 warnings in one game's build. This
// file makes the warning an error, and makes typed calls of several kinds
@:buildXml('<files id="haxe"><compilerflag value="-Werror=enum-compare" unless="windows || emscripten"/></files>')
class Main {
	static function main() {
		var f:Dynamic = function(a:Int, b:Bool, c:Float, d:String):String return '$a $b $c $d';
		var g:(Int, Bool, Float, String) -> String = f;
		Sys.println(g(1, true, 2.5, "x"));
	}
}
