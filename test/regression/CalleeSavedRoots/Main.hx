import cpp.vm.Gc;
import cpp.vm.WeakRef;
import sys.thread.Lock;
import sys.thread.Thread;

// Each register that a call preserves in turn holds the only pointer to an
// object, with nothing but its complement in memory, while its thread collects
// and then while it waits in a GC-free zone as another thread collects. The
// collector has to find the pointer there, which takes reading the registers.
// On Android it lost the object: the x86_64 and ARMv7 builds read none, and the
// ARM64 build read them with setjmp, which scrambles what it stores there.
//
// MSVC has no inline assembly for x64, so there are no registers to try there.

private class Held {
	public var value:Int;

	public function new(value:Int) {
		this.value = value;
	}
}

@:cppFileCode('
#include <stdint.h>

typedef void (*HeldCall)();

// hold_REG(hidden, call) calls call() with ~hidden in REG
#if defined(__GNUC__) && defined(__x86_64__) && !defined(_WIN32)

#define HOLD(REG) \\
	extern "C" void hold_##REG(uintptr_t, HeldCall) __asm__("hold_" #REG); \\
	__asm__(".text\\n" \\
		"hold_" #REG ":\\n" \\
		"pushq %" #REG "\\n" \\
		"movq %rdi, %" #REG "\\n" \\
		"notq %" #REG "\\n" \\
		"callq *%rsi\\n" \\
		"popq %" #REG "\\n" \\
		"retq\\n");
#define HOLD_ALL(X) X(rbx) X(rbp) X(r12) X(r13) X(r14) X(r15)

#elif defined(__GNUC__) && defined(__i386__)

#define HOLD(REG) \\
	extern "C" void hold_##REG(uintptr_t, HeldCall) __asm__("hold_" #REG); \\
	__asm__(".text\\n" \\
		"hold_" #REG ":\\n" \\
		"pushl %" #REG "\\n" \\
		"movl 8(%esp), %" #REG "\\n" \\
		"notl %" #REG "\\n" \\
		"movl 12(%esp), %eax\\n" \\
		"subl $8, %esp\\n" \\
		"calll *%eax\\n" \\
		"addl $8, %esp\\n" \\
		"popl %" #REG "\\n" \\
		"retl\\n");
#define HOLD_ALL(X) X(ebx) X(ebp) X(esi) X(edi)

#elif defined(__GNUC__) && defined(__aarch64__) && defined(__LP64__)

#define HOLD(REG) \\
	extern "C" void hold_##REG(uintptr_t, HeldCall) __asm__("hold_" #REG); \\
	__asm__(".text\\n.p2align 2\\n" \\
		"hold_" #REG ":\\n" \\
		"stp x29, x30, [sp, #-32]!\\n" \\
		"str " #REG ", [sp, #16]\\n" \\
		"mvn " #REG ", x0\\n" \\
		"blr x1\\n" \\
		"ldr " #REG ", [sp, #16]\\n" \\
		"ldp x29, x30, [sp], #32\\n" \\
		"ret\\n");
#define HOLD_ALL(X) X(x19) X(x20) X(x21) X(x22) X(x23) X(x24) X(x25) X(x26) X(x27) X(x28) X(x29)

#elif defined(__GNUC__) && defined(__arm__) && (!defined(__thumb__) || defined(__thumb2__))

// The assembler may be in either state, so each function says which it is in
#ifdef __thumb__
#define HOLD_STATE ".thumb\\n.thumb_func\\n"
#else
#define HOLD_STATE ".arm\\n"
#endif
#define HOLD(REG) \\
	extern "C" void hold_##REG(uintptr_t, HeldCall) __asm__("hold_" #REG); \\
	__asm__(".syntax unified\\n.text\\n.p2align 2\\n" HOLD_STATE \\
		".type hold_" #REG ", %function\\n" \\
		"hold_" #REG ":\\n" \\
		"push {" #REG ", lr}\\n" \\
		"mvn " #REG ", r0\\n" \\
		"blx r1\\n" \\
		"pop {" #REG ", pc}\\n");
#define HOLD_ALL(X) X(r4) X(r5) X(r6) X(r7) X(r8) X(r9) X(r10) X(r11)

#endif

#ifdef HOLD_ALL
HOLD_ALL(HOLD)
#define HOLDER(REG) { #REG, hold_##REG },
static const struct { const char *name; void (*hold)(uintptr_t, HeldCall); } holders[] = { HOLD_ALL(HOLDER) };
static int holderCount() { return (int)(sizeof(holders)/sizeof(holders[0])); }
static ::String holderName(int inIndex) { return ::String(holders[inIndex].name); }

// Clears the copies of the pointer that making the object left on the stack.
// Not inlined, so that its words are below those of hold
__attribute__((noinline)) static void scrub()
{
	volatile char words[16384];
	for(size_t i=0;i<sizeof(words);i++)
		words[i] = 0;
}

static void hold(int inIndex, uintptr_t inHidden, HeldCall inCall)
{
	scrub();
	holders[inIndex].hold(inHidden, inCall);
}
#else
static int holderCount() { return 0; }
static ::String holderName(int inIndex) { return ::String(); }
static void hold(int inIndex, uintptr_t inHidden, HeldCall inCall) { }
#endif
')
class Main {
	static final TRIES = 10;
	static final asked:Lock = new Lock();
	static final collected:Lock = new Lock();
	static var asking:Bool = true;

	@:noInline static function makeHidden(refs:Array<WeakRef<Held>>):cpp.UInt64 {
		var held:Held = new Held(refs.length);
		refs.push(new WeakRef(held));
		return untyped __cpp__("~(uintptr_t){0}.mPtr", held);
	}

	static function collect():Void {
		Gc.run(true);
	}

	static function waitForCollection():Void {
		asked.release();
		collected.wait();
	}

	static function lostFrom(call:cpp.Callable<Void->Void>):String {
		var lost:Array<String> = [];
		var count:Int = untyped __cpp__("holderCount()");
		for (i in 0...count) {
			var gone:Int = 0;
			for (j in 0...TRIES) {
				var refs:Array<WeakRef<Held>> = [];
				var hidden:cpp.UInt64 = makeHidden(refs);
				untyped __cpp__("hold({0}, {1}, {2})", i, hidden, call);
				if (refs[0].get() == null) {
					gone++;
				}
			}
			if (gone > 0) {
				var name:String = untyped __cpp__("holderName({0})", i);
				lost.push('$name $gone of $TRIES');
			}
		}
		return lost.length == 0 ? "none lost" : lost.join(", ");
	}

	static function main() {
		Sys.println("collecting: " + lostFrom(cpp.Callable.fromStaticFunction(collect)));

		var ended:Lock = new Lock();
		Thread.create(() -> {
			asked.wait();
			while (asking) {
				Gc.run(true);
				collected.release();
				asked.wait();
			}
			ended.release();
		});
		Sys.println("waiting: " + lostFrom(cpp.Callable.fromStaticFunction(waitForCollection)));
		asking = false;
		asked.release();
		ended.wait();
	}
}
