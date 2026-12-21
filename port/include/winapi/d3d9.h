#ifndef WINAPI_D3D9_H_
#define WINAPI_D3D9_H_

#include <x86.h>
#include <winapi/types.h>

namespace win32
{

class WinApplication;

}

namespace win32 { namespace d3d9
{

x86::reg32 Direct3DCreate9(WinApplication* app, x86::CPU& cpu, UINT SDKVersion);

}}

#endif
