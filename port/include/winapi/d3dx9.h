#ifndef WINAPI_D3DX9_H_
#define WINAPI_D3DX9_H_

#include <x86.h>

namespace win32
{

class WinApplication;

}

namespace win32 { namespace d3dx9
{

void CreateEffectPool(WinApplication* app, x86::CPU& cpu);
void CreateEffect(WinApplication* app, x86::CPU& cpu);
void MatrixMultiply(WinApplication* app, x86::CPU& cpu);
void Vec3Transform(WinApplication* app, x86::CPU& cpu);
void Vec4Transform(WinApplication* app, x86::CPU& cpu);
void MatrixTranspose(WinApplication* app, x86::CPU& cpu);

void transform(const float v[4], const float m[16], float r[4]);

}}

#endif
