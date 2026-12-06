// A library built against hxcpp's CFFI, which exports hx_set_loader, and with
// DEFINE_ENTRY_POINT a __neko_entry_point as well, which the loader calls
#define IMPLEMENT_API
#include <hx/CFFI.h>

static int sEntryCalls = 0;
DEFINE_ENTRY_POINT(cffiEntry);
extern "C" void cffiEntry() { sEntryCalls++; }

value shadowedPresent(value inValue) { return inValue; }
DEFINE_PRIM(shadowedPresent,1);

value entryCalls() { return alloc_int(sEntryCalls); }
DEFINE_PRIM(entryCalls,0);

value pathPresent(value inValue) { return inValue; }
DEFINE_PRIM(pathPresent,1);
