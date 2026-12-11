#include "GcRegCapture.h"

#include <string.h>

#if defined(_MSC_VER)
   #define HX_CAPTURE_NOINLINE __declspec(noinline)
#else
   #define HX_CAPTURE_NOINLINE __attribute__((noinline))
#endif

namespace hx {

#if defined(HXCPP_CAPTURE_SETJMP) || defined(HXCPP_CAPTURE_CONTEXT) || defined(HXCPP_CAPTURE_x86) || defined(HXCPP_CAPTURE_x64) \
   || defined(HXCPP_CAPTURE_ARM64) || defined(HXCPP_CAPTURE_ARM) // {

HX_NO_SANITIZE_ADDRESS
size_t CopyStackWords(void **outWords, void *inFrom, int *inTopOfStack)
{
   // Start on a word boundary, rounding down into the frame being copied, so the
   // copied words hold the pointers stored there rather than halves of two
   void **from = (void **)((size_t)inFrom & ~(sizeof(void *) - 1));
   void **to = (void **)inTopOfStack;
   if (!to || to <= from)
      return 0;

   size_t words = (size_t)(to - from);
   if (words > CAPTURE_FRAME_WORDS)
      words = CAPTURE_FRAME_WORDS;
   // Not memcpy, which AddressSanitizer checks even here
   for(size_t i=0;i<words;i++)
      outWords[i] = ((void * volatile *)from)[i];
   return words;
}

// Not inlined, so this frame is below the capturing function's and copying up
// from one of its locals takes in all of the capturing frame, save area included.
HX_CAPTURE_NOINLINE size_t CaptureCallerFrame(void **outWords, int *inTopOfStack)
{
   volatile int marker = 0;
   return CopyStackWords(outWords, (void *)&marker, inTopOfStack);
}

#endif // }

} // end namespace hx


#ifdef HXCPP_CAPTURE_SETJMP // {

// Nothing

#elif defined(HXCPP_CAPTURE_CONTEXT) // } {

// RtlCaptureContext and CopyStackWords

#elif defined(HXCPP_CAPTURE_x86) // }  {

namespace hx {

void CaptureX86(RegisterCaptureBuffer &outBuffer)
{
   void *regEsi;
   void *regEdi;
   void *regEbx;
   // EBP is another callee-saved general register when frame pointers are
   // omitted. A live object may be held only there across a collection.
   void *regEbp;
   asm ("mov %%esi, %0\n\t" : "=r" (regEsi) );
   asm ("mov %%edi, %0\n\t" : "=r" (regEdi) );
   asm ("mov %%ebx, %0\n\t" : "=r" (regEbx) );
   asm ("mov %%ebp, %0\n\t" : "=r" (regEbp) );
   outBuffer.esi = regEsi;
   outBuffer.edi = regEdi;
   outBuffer.ebx = regEbx;
   outBuffer.ebp = regEbp;
}

} // end namespace hx

#elif defined(HXCPP_CAPTURE_x64) // } {

namespace hx {

void CaptureX64(RegisterCaptureBuffer &outBuffer)
{
      void *regBx;
      void *regBp;
      void *regDi;
      void *reg12;
      void *reg13;
      void *reg14;
      void *reg15;
      asm ("movq %%rbx, %0\n\t" : "=r" (regBx) );
      asm ("movq %%rbp, %0\n\t" : "=r" (regBp) );
      asm ("movq %%rdi, %0\n\t" : "=r" (regDi) );
      asm ("movq %%r12, %0\n\t" : "=r" (reg12) );
      asm ("movq %%r13, %0\n\t" : "=r" (reg13) );
      asm ("movq %%r14, %0\n\t" : "=r" (reg14) );
      asm ("movq %%r15, %0\n\t" : "=r" (reg15) );
      outBuffer.rbx = regBx;
      outBuffer.rbp = regBp;
      outBuffer.rdi = regDi;
      outBuffer.r12 = reg12;
      outBuffer.r13 = reg13;
      outBuffer.r14 = reg14;
      outBuffer.r15 = reg15;
}

} // end namespace hx


#elif defined(HXCPP_CAPTURE_ARM64) // } {

namespace hx {

void CaptureArm64(RegisterCaptureBuffer &outBuffer)
{
   asm volatile (
      "stp x19, x20, [%0]\n\t"
      "stp x21, x22, [%0, #16]\n\t"
      "stp x23, x24, [%0, #32]\n\t"
      "stp x25, x26, [%0, #48]\n\t"
      "stp x27, x28, [%0, #64]\n\t"
      "str x29, [%0, #80]\n\t"
      "stp d8, d9, [%0, #88]\n\t"
      "stp d10, d11, [%0, #104]\n\t"
      "stp d12, d13, [%0, #120]\n\t"
      "stp d14, d15, [%0, #136]\n\t"
      : : "r" (outBuffer.registers) : "memory");
}

} // end namespace

#elif defined(HXCPP_CAPTURE_ARM) // } {

namespace hx {

void CaptureArm(RegisterCaptureBuffer &outBuffer)
{
   asm volatile ("stmia %0, {r4-r11}\n\t" : : "r" (outBuffer.registers) : "memory");
}

} // end namespace

#else // }  {

namespace hx {

// Put this function here so we can be reasonablly sure that "this" register and
// the 4 registers that may be used to pass args are on the stack.
int RegisterCapture::Capture(int *inTopOfStack,int **inBuf,int &outSize,int inMaxSize, int *inBottom)
{
	int size = ( (char *)inTopOfStack - (char *)inBottom )/sizeof(void *);
	if (size>inMaxSize)
		size = inMaxSize;
	outSize = size;
	if (size>0)
	   memcpy(inBuf,inBottom,size*sizeof(void*));
	return 1;
}


RegisterCapture *gRegisterCaptureInstance = 0;
RegisterCapture *RegisterCapture::Instance()
{
	if (!gRegisterCaptureInstance)
		gRegisterCaptureInstance = new RegisterCapture();
	return gRegisterCaptureInstance;
}

} // end namespace hx

#endif // }
