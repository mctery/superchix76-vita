#ifndef LIB_GUEST_H_
#define LIB_GUEST_H_

#include <lib/winapp.h>
#include <recomp.h>
#include <cstring>

namespace x86
{
extern const uint32_t TimestampMhz;
}

namespace native {

inline x86::reg8* host(x86::reg32 address)
{
    return win32::g_guestBase + address;
}

inline void callGuest(win32::WinApplication* app, x86::CPU& cpu, x86::reg32 address)
{
    cpu.ip = address;
    cpu.esp -= 4;
    app->dynamic_call(address, cpu);
}

inline bool overlaps(x86::reg32 a, uint64_t aSize, x86::reg32 b, uint64_t bSize)
{
    return a < b + bSize && b < a + aSize;
}

}

#endif
