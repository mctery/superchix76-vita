#pragma once
// Helpers of the functions of the game that are written natively (fastdraw.cpp, fastlight.cpp): guest memory, arguments, calls.
#include "neon.h"

#include <lib/winapp.h>
#include <lib/memmap.h>
#include <cpu.h>

#include <cstring>
#include <initializer_list>

namespace sc76
{

using x86::reg32;
typedef win32::WinApplication App;
typedef x86::CPU CPU;

namespace native
{

template<class T> inline T* at(reg32 address)       { return reinterpret_cast<T*>(win32::g_guestBase + address); }
inline reg32 word(reg32 address)                    { return *at<reg32>(address); }
inline reg32 arg(const CPU& cpu, int n)             { return *at<reg32>(cpu.esp + 4 * n); }
inline void ret(CPU& cpu)                           { cpu.esp += 4; }
inline void ret(CPU& cpu, reg32 value)              { cpu.eax = value; cpu.esp += 4; }

// Calls a translated function (cdecl) with these arguments; the registers of the caller stay as they are.
template<class F> inline reg32 call(App* app, CPU& cpu, F function, std::initializer_list<reg32> arguments)
{
    const reg32 ebx = cpu.ebx, esi = cpu.esi, edi = cpu.edi, ebp = cpu.ebp, esp = cpu.esp;
    reg32 n = reg32(arguments.size());
    cpu.esp = esp - 4 * n;
    reg32* stack = at<reg32>(cpu.esp);
    for (reg32 a : arguments)
        *stack++ = a;
    cpu.esp -= 4;                       // the return address
    function(app, cpu);
    cpu.ebx = ebx, cpu.esi = esi, cpu.edi = edi, cpu.ebp = ebp, cpu.esp = esp;
    return cpu.eax;
}

inline reg32 callAddress(App* app, CPU& cpu, reg32 function, std::initializer_list<reg32> arguments)
{
    return call(app, cpu, [function](App* a, CPU& c) { a->dynamic_call(function, c); }, arguments);
}

// 0x46d350: square roots from two tables, for odd and even exponents.
inline float32x4_t root(float32x4_t v)
{
    const uint32x4_t u = vaddq_u32(vreinterpretq_u32_f32(v), vdupq_n_u32(0x800));
    const uint32x4_t table = vbslq_u32(vtstq_u32(u, vdupq_n_u32(0x800000)), vdupq_n_u32(word(0x4f1a44)), vdupq_n_u32(word(0x4f1a48)));
    uint32_t address[4];
    lanes(vaddq_u32(table, vshlq_n_u32(vandq_u32(vshrq_n_u32(u, 12), vdupq_n_u32(0x7ff)), 2)), address);
    uint32x4_t r = vdupq_n_u32(0);
    r = vld1q_lane_u32(at<uint32_t>(address[0]), r, 0);
    r = vld1q_lane_u32(at<uint32_t>(address[1]), r, 1);
    r = vld1q_lane_u32(at<uint32_t>(address[2]), r, 2);
    r = vld1q_lane_u32(at<uint32_t>(address[3]), r, 3);
    r = vaddq_u32(r, vshrq_n_u32(vandq_u32(u, vdupq_n_u32(0x7f800000)), 1));
    return vreinterpretq_f32_u32(vbicq_u32(r, vceqq_u32(vreinterpretq_u32_f32(v), vdupq_n_u32(0))));
}

}

}
