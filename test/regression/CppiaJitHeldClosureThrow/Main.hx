// A script function held in a local and called with its result boxed, as for an
// argument of Sys.println, that throws instead of returning: under the JIT the
// call boxed what was in the result slot before it checked for the exception,
// and a String there ended the process
function main() {
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [false, true]) {
		cpp.cppia.Host.enableJit(jit);
		Sys.println(jit ? "jitted" : "interpreted");
		cpp.cppia.Host.runFile(script);
	}
}
