package hxcpp;

#if !cpp
#error "FunctionArgs is available on the cpp and cppia targets"
#end

/**
	How many parameters a function value declares, as the runtime knows it.

	```haxe
	function pair(a:Int, b:Int) return a + b;
	FunctionArgs.count(pair); // 2
	```

	It answers for every kind of function value: a method closed over its
	object, a static or local function taken as a value, an enum constructor,
	and one that `Reflect.field` gives, in compiled code and in a cppia script,
	interpreted or under the JIT. Optional parameters count. It is `-1` for a
	function that takes any number of arguments, as one `Reflect.makeVarArgs`
	makes, for a value that is not a function, and for null.

	Calls are not changed by it: a call with the wrong number of arguments
	still throws where it threw before. A runtime of a language whose calls
	drop extra arguments, as AS3's do, can read the count to drop them itself.

	Builds that use it need `-lib hxcpp` or `-lib libhxcpp`, as
	`hxcpp.gc.Incremental` does, and a cppia script needs a host from libhxcpp
	6.1.1 or later.
**/
class FunctionArgs
{
	/**
		The number of parameters `f` declares, or `-1` where that cannot be
		known: `f` takes any number of arguments, is not a function, or is null.
	**/
	public static inline function count(f:Dynamic):Int
	{
		return untyped __global__.__hxcpp_function_arg_count(f);
	}
}
