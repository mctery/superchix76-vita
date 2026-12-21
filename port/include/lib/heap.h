#ifndef LIB_HEAP_H_
#define LIB_HEAP_H_

#include <x86.h>

namespace win32
{

namespace heap
{

x86::reg32 allocate(x86::reg32 size, bool zero);
bool release(x86::reg32 address);
x86::reg32 size(x86::reg32 address);
x86::reg32 used();

}

}

#endif
