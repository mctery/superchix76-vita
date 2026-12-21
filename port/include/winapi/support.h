#ifndef WINAPI_SUPPORT_H_
#define WINAPI_SUPPORT_H_

#include <lib/winapp.h>

namespace win32
{

inline x86::reg32 callerAddress(WinApplication* app, const x86::CPU& cpu)
{
    return app->getMemory<x86::reg32>(cpu.esp);
}

[[noreturn]] void unsupported(WinApplication* app, const x86::CPU& cpu, const char* api, const char* format, ...)
    __attribute__((format(printf, 4, 5)));

void offline(WinApplication* app, const x86::CPU& cpu, const char* api);

void setLastError(WinApplication* app, const x86::CPU& cpu, x86::reg32 error);

namespace error
{
enum : x86::reg32
{
    Success             = 0,
    FileNotFound        = 2,
    PathNotFound        = 3,
    AccessDenied        = 5,
    InvalidHandle       = 6,
    NoMoreFiles         = 18,
    NotSupported        = 50,
    InvalidParameter    = 87,
    CallNotImplemented  = 120,
    InsufficientBuffer  = 122,
    AlreadyExists       = 183,
    DeviceNotConnected  = 1167,
};
}

}

#endif
