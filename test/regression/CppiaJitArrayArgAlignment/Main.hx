// The JIT passes a String or Float element to the helpers behind contains,
// remove, indexOf, lastIndexOf, unshift and insert by its address in a jit
// temporary, which is only 4-byte aligned. An Int temporary held before it, as
// the result of held(one) is here and insert's position always is, puts it at
// an odd multiple of 4 on 64-bit. The helpers read the element in place, which
// UBSan reported. unshift is only checked for its result: as a statement, it
// runs with no temporary held.
// The same cases run as compiled code, then as a script with the JIT off and on,
// and print the same lines each time.
function main() {
	Sys.println("-- compiled");
	Cases.Run.run();
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [false, true]) {
		Sys.println(jit ? "-- script, JIT on" : "-- script, JIT off");
		cpp.cppia.Host.enableJit(jit);
		try {
			cpp.cppia.Host.runFile(script);
		} catch (e:Dynamic) {
			Sys.println("error: " + e);
		}
	}
}
