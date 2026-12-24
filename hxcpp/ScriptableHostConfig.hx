package hxcpp;

#if macro
import haxe.macro.Compiler;
import haxe.macro.Context;
#end

/**
	Keeps in a host for cppia scripts the classes of this library that a script
	may look for by name when it runs, whether the host's own code names them or
	not. `extraParams.hxml` calls it, so every host built with `-D scriptable` and
	`-lib hxcpp` or `-lib libhxcpp` has them.

	A script that names `hxcpp.FunctionArgs` calls a builtin that a host from
	before 6.2.0 does not have, and such a host does not load it. One that looks
	the class up with `Type.resolveClass` loads anywhere, and finds out.
**/
class ScriptableHostConfig {
	public static macro function configure():haxe.macro.Expr {
		if (Context.defined("cpp") && Context.defined("scriptable") && !Context.defined("cppia")) {
			var name = "hxcpp.FunctionArgs";
			Compiler.keep(name, false);
			#if (haxe_ver >= 4.3)
			Context.onAfterInitMacros(() -> Context.getType(name));
			#else
			Context.getType(name);
			#end
		}
		return macro null;
	}
}
