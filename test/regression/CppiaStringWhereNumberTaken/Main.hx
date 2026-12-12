import HostSide;

// A String given where a host method takes a Bool, an Int or a Float, through a
// Dynamic type parameter, as OpenFL's Vector<Dynamic> takes one. Compiled code
// reads the String as a number. The interpreter read a String variable as 0,
// and the JIT could not compile the function that made the call
function main() {
	Sys.println("compiled");
	Pushes.run(Sys.println);
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [false, true]) {
		cpp.cppia.Host.enableJit(jit);
		Sys.println(jit ? "jitted" : "interpreted");
		cpp.cppia.Host.runFile(script);
	}
}
