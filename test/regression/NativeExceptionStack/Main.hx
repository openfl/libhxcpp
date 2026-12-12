import haxe.CallStack;

class Main {
	static var depth = 0;
	// Called through a variable, so the compiler cannot turn the recursion into a loop
	static var next:Int->Int;

	static function dig(levels:Int):Int {
		if (levels == 0)
			throw "deep";
		final result = next(levels - 1);
		depth++;
		return result;
	}

	@:noInline
	static function nullField(object:{value:Int}):Int {
		return object.value;
	}

	static function stackOf(action:() -> Void):Array<StackItem> {
		try {
			action();
		} catch (e:Dynamic) {
			return CallStack.exceptionStack();
		}
		return null;
	}

	// A native frame is Method(module, "0x..."), the address in the module's file
	static function isNative(item:StackItem):Bool {
		return switch item {
			case Method(module, address): module != "" && ~/^0x[0-9a-f]+$/.match(address);
			default: false;
		}
	}

	static function inProgram(stack:Array<StackItem>):Bool {
		final program = new haxe.io.Path(Sys.programPath()).file;
		for (item in stack)
			switch item {
				case Method(module, _) if (new haxe.io.Path(module).file == program):
					return true;
				default:
			}
		return false;
	}

	static function main() {
		next = dig;
		final shallow = stackOf(() -> dig(0));
		final deep = stackOf(() -> dig(20));
		Sys.println("frames: " + (shallow.length > 0));
		Sys.println("native frames: " + Lambda.foreach(shallow, isNative));
		Sys.println("frames in the program: " + inProgram(shallow));
		Sys.println("deeper throw, more frames: " + (deep.length >= shallow.length + 20));
		final nullStack = stackOf(() -> nullField(null));
		Sys.println("null reference frames: " + (nullStack.length > 0 && Lambda.foreach(nullStack, isNative)));
		Sys.println("as text: " + (CallStack.toString(shallow).indexOf("::") < 0 && CallStack.toString(shallow).indexOf(".0x") > 0));
		if (Sys.getEnv("SHOW_FRAMES") != null)
			Sys.println(CallStack.toString(deep));
	}
}
