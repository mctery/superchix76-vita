#ifndef LIB_TIMER_H_
#define LIB_TIMER_H_

#include <lib/winapp.h>
#include <winapi/types.h>
#include <cstdint>

namespace win32
{

void getSystemTime(SYSTEMTIME* systemTime);
x86::reg32 timeGetTickCount();

class Timer
{
public:
    typedef void (*NativeCallback)(WinApplication* app, x86::reg32 callback, x86::reg32 id, x86::reg32 parameter);

    static x86::reg32 set(WinApplication* app, x86::reg32 delayMs, x86::reg32 callback, x86::reg32 parameter,
                          bool periodic);
    static bool kill(x86::reg32 id);
    static void setNativeCallback(x86::reg32 callback, NativeCallback native);
    static void runGuest(WinApplication* app, x86::reg32 callback, x86::reg32 id, x86::reg32 parameter);

    static void init();
    static void fini();
};

}

#endif
