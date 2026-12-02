// A Bool argument with a default, left out, comes as an hx::Null<bool> built
// from null. Its value used to be left unset: GCC at -O2 can turn
// `isNull ? true : value` into `isNull | value`, which then read the bytes the
// caller's frame held, and an omitted `compress:Bool = true` arrived as 23.
// Here each kind of Null is built over bytes that are not a bool, so the value
// it leaves shows whatever the optimizer does with it.
@:cppFileCode('
#include <new>

template<typename T, typename F>
static int valueOver(F make)
{
   alignas(hx::Null<T>) unsigned char buffer[sizeof(hx::Null<T>)];
   // Through volatile, or the compiler drops the stores, as the bytes of a new object are indeterminate
   volatile unsigned char *fill = buffer;
   for (int i = 0; i < (int)sizeof(buffer); i++)
      fill[i] = 0xFE;
   hx::Null<T> *built = make(buffer);
   const volatile unsigned char *value = (const volatile unsigned char *)&built->value;
   int result = 0;
   for (int i = 0; i < (int)sizeof(T); i++)
      result |= value[i];
   return result;
}
')
class Main {
	static function report(what:String, value:Int):Void {
		Sys.println(what + ": " + (value == 0 ? "cleared" : "left as " + value));
	}

	static function main() {
		report("Null<bool>()", untyped __cpp__("valueOver<bool>([](void *at) { return new (at) hx::Null<bool>(); })"));
		report("Null<bool>(null)", untyped __cpp__("valueOver<bool>([](void *at) { return new (at) hx::Null<bool>(null()); })"));
		report("Null<bool>(null Dynamic)", untyped __cpp__("valueOver<bool>([](void *at) { return new (at) hx::Null<bool>(Dynamic()); })"));
		report("Null<bool>(null Variant)", untyped __cpp__("valueOver<bool>([](void *at) { return new (at) hx::Null<bool>(cpp::Variant()); })"));
		report("Null<int>(null)", untyped __cpp__("valueOver<int>([](void *at) { return new (at) hx::Null<int>(null()); })"));
		report("Null<double>(null)", untyped __cpp__("valueOver<double>([](void *at) { return new (at) hx::Null<double>(null()); })"));
		Sys.println("default true: " + defaulted());
	}

	static function defaulted(flag:Bool = true):Bool {
		return flag;
	}
}
