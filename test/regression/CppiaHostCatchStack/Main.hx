// An exception a script throws and does not catch reaches the host, and
// haxe.CallStack.exceptionStack() there gives the script's calls it came
// through, the innermost first, whether the script ran interpreted or under
// the JIT. Compiled code hands the exception on as a pending one, and where
// it left compiled code it was thrown as if for the first time, which emptied
// the stack: a host that reports an uncaught script error with its calls,
// as a debug build of a host does, had none to report with the JIT on.
class Main {
	static function main() {
		// Named here so that the host has it
		new HostSide.HostBase().act();

		var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
		for (jit in [false, true]) {
			cpp.cppia.Host.enableJit(jit);
			Sys.println(jit ? "jit" : "interpreted");
			HostSide.jit = jit;
			try {
				cpp.cppia.Host.runFile(script);
			} catch (e:Dynamic) {
				HostSide.show("thrown by the script's main", e);
			}
		}
	}
}
