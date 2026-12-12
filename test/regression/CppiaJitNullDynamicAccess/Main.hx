// With HXCPP_CHECK_POINTER, a cppia script's use of a null object is a Null
// Object Reference that the script can catch. Under the JIT four uses went to
// native code unchecked and ended the process: the length of an
// Array<Dynamic>, a write to a field of a Dynamic or of a structure, and an
// index of a Dynamic. Runs the script interpreted and then under the JIT.
function main() {
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [false, true]) {
		cpp.cppia.Host.enableJit(jit);
		Sys.println(jit ? "jit" : "interpreted");
		cpp.cppia.Host.runFile(script);
	}
}
