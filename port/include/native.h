#ifndef NATIVE_H_
#define NATIVE_H_

#include <lib/winapp.h>

namespace rc
{

typedef void (*NativeFunction)(win32::WinApplication* app, x86::CPU& cpu);
typedef void (*NativeHook)(x86::reg32 address, NativeFunction run, win32::WinApplication* app, x86::CPU& cpu);
extern NativeHook g_nativeHook;

}

namespace rc { extern bool g_translated; }
#define RC_NATIVE(address, native, guest) (__builtin_expect(rc::g_translated, 0) ? guest(app, cpu) : native(app, cpu))

#endif
