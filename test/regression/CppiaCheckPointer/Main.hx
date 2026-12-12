// HXCPP_CPPIA_CHECK_POINTER has cppia check the objects a script uses for
// null, as HXCPP_CHECK_POINTER does, without the checks that define adds to
// compiled code. A script's use of a null object is then a Null Object
// Reference that the script can catch, interpreted and under the JIT, where a
// host with neither define ends the process.
@:cppFileCode('
#ifdef HXCPP_CHECK_POINTER
#define COMPILED_CODE_CHECKS true
#else
#define COMPILED_CODE_CHECKS false
#endif
')
class Main {
	static function main() {
		// Named here so that the host has them
		var thing = new HostThing();
		var kind = HostThing.HostKind.Pair(thing.method());

		// A debug build, and one with the debugger, turn HXCPP_CHECK_POINTER on themselves
		var asked = #if (debug || HXCPP_DEBUGGER || HXCPP_CHECK_POINTER) true #else false #end;
		var checks:Bool = untyped __cpp__("COMPILED_CODE_CHECKS");
		Sys.println("compiled code checks its pointers only where that was asked for: " + (checks == asked));

		var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
		for (jit in [false, true]) {
			cpp.cppia.Host.enableJit(jit);
			Sys.println(jit ? "jit" : "interpreted");
			cpp.cppia.Host.runFile(script);
		}
	}
}
