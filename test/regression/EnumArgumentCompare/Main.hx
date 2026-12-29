function main() {
	Compiled.main();
	var script = haxe.io.Path.join([haxe.io.Path.directory(Sys.programPath()), "script.cppia"]);
	for (jit in [false, true]) {
		cpp.cppia.Host.enableJit(jit);
		cpp.cppia.Host.runFile(script);
	}
}
