// Stands in for a library built for the Neko VM, such as Neko's own std.ndll:
// it exports __neko_entry_point and primitives in Neko's form, and nothing of
// hxcpp's CFFI, so no hx_set_loader.  A real one's entry needs a running Neko
// VM; this one ends the process, so a loader that calls it fails the test
#include <stdio.h>
#include <stdlib.h>

#ifdef _WIN32
#define NEKO_EXPORT extern "C" __declspec(dllexport)
#else
#define NEKO_EXPORT extern "C" __attribute__((visibility("default")))
#endif

static void nekoEntry()
{
   fprintf(stderr, "the Neko VM library's entry point was called\n");
   fflush(stderr);
   _Exit(3);
}

NEKO_EXPORT void *__neko_entry_point() { return (void *)&nekoEntry; }

static void *nekoPrimitive() { return 0; }

NEKO_EXPORT void *probe__0() { return (void *)&nekoPrimitive; }
NEKO_EXPORT void *shadowedPresent__1() { return (void *)&nekoPrimitive; }
