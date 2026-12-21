#ifndef RECOMP_H_
#define RECOMP_H_

#include <x86.h>
#include <lib/memmap.h>
#include <csetjmp>
#include <cstring>

namespace win32
{
class WinApplication;
}

namespace rc
{

inline x86::reg8* host(x86::reg32 address)
{
    return win32::g_guestBase + address;
}

jmp_buf& jumpBuffer(win32::WinApplication* app, x86::CPU& cpu, x86::reg32 guestBuffer);
[[noreturn]] void longJump(win32::WinApplication* app, x86::CPU& cpu, x86::reg32 guestBuffer);

struct Division
{
    x86::reg32 quotient;
    x86::reg32 remainder;
};

inline Division divideWide(x86::reg32 hi, x86::reg32 lo, x86::reg32 d)
{
    const double estimate = (double(hi) * 0x1p32 + double(lo)) / double(d);
    float bits;
    asm("vcvt.u32.f64 %0, %P1" : "=t"(bits) : "w"(estimate));
    x86::reg32 q;
    memcpy(&q, &bits, sizeof(q));
    const x86::reg64 n = (x86::reg64(hi) << 32) | lo;
    x86::sreg64 r = x86::sreg64(n - x86::reg64(q) * d);
    if (r < 0)
    {
        --q;
        r += d;
    }
    else if (x86::reg64(r) >= d)
    {
        ++q;
        r -= d;
    }
    return {q, x86::reg32(r)};
}

[[gnu::noinline, gnu::cold]] inline Division divideUnsignedWide(x86::reg32 hi, x86::reg32 lo, x86::reg32 d)
{
    const x86::reg64 n = (x86::reg64(hi) << 32) | lo;
    return {x86::reg32(n / d), x86::reg32(n % d)};
}

[[gnu::noinline, gnu::cold]] inline Division divideSignedWide(x86::reg32 hi, x86::reg32 lo, x86::reg32 d)
{
    const x86::sreg64 n = x86::sreg64((x86::reg64(hi) << 32) | lo);
    return {x86::reg32(n / x86::sreg32(d)), x86::reg32(n % x86::sreg32(d))};
}

inline Division divideUnsigned(x86::reg32 hi, x86::reg32 lo, x86::reg32 d)
{
    if (hi == 0 && d != 0)
        return {lo / d, lo % d};
    if (hi < d)
        return divideWide(hi, lo, d);
    return divideUnsignedWide(hi, lo, d);
}

inline Division divideSigned(x86::reg32 hi, x86::reg32 lo, x86::reg32 d)
{
    if (hi == x86::reg32(x86::sreg32(lo) >> 31) && d + 1u > 1u)
        return {x86::reg32(x86::sreg32(lo) / x86::sreg32(d)), x86::reg32(x86::sreg32(lo) % x86::sreg32(d))};
    return divideSignedWide(hi, lo, d);
}

constexpr float f32(x86::reg32 bits)    { return __builtin_bit_cast(float, bits); }
constexpr double f64(x86::reg64 bits)   { return __builtin_bit_cast(double, bits); }

template< typename T >
inline T load(x86::reg32 address)
{
    T value;
    memcpy(&value, win32::g_guestBase + address, sizeof(T));
    return value;
}

template< typename T >
inline void store(x86::reg32 address, T value)
{
    memcpy(win32::g_guestBase + address, &value, sizeof(T));
}

inline x86::reg8 ld8(x86::reg32 address)    { return load<x86::reg8>(address); }
inline x86::reg16 ld16(x86::reg32 address)  { return load<x86::reg16>(address); }
inline x86::reg32 ld32(x86::reg32 address)  { return load<x86::reg32>(address); }
inline x86::reg64 ld64(x86::reg32 address)  { return load<x86::reg64>(address); }
inline float ldf32(x86::reg32 address)      { return load<float>(address); }
inline double ldf64(x86::reg32 address)     { return load<double>(address); }

typedef float __attribute__((may_alias)) AlignedFloat;
#ifdef RC_CHECK_ALIGNMENT
void unaligned(x86::reg32 address, const char* function);
#define RC_ALIGNED(address) if ((address) & 3) unaligned(address, function)
inline float ldf32a(x86::reg32 address, const char* function = __builtin_FUNCTION())
{
    RC_ALIGNED(address);
    return load<float>(address);
}
inline void stf32a(x86::reg32 address, float value, const char* function = __builtin_FUNCTION())
{
    RC_ALIGNED(address);
    store(address, value);
}
#else
inline float ldf32a(x86::reg32 address)             { return *reinterpret_cast<const AlignedFloat*>(win32::g_guestBase + address); }
inline void stf32a(x86::reg32 address, float value) { *reinterpret_cast<AlignedFloat*>(win32::g_guestBase + address) = value; }
#endif

inline void st8(x86::reg32 address, x86::reg8 value)    { store(address, value); }
inline void st16(x86::reg32 address, x86::reg16 value)  { store(address, value); }
inline void st32(x86::reg32 address, x86::reg32 value)  { store(address, value); }
inline void st64(x86::reg32 address, x86::reg64 value)  { store(address, value); }
inline void stf32(x86::reg32 address, float value)      { store(address, value); }
inline void stf64(x86::reg32 address, double value)     { store(address, value); }

}

#endif
