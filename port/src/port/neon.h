#pragma once
// NEON operations that the compiler only makes from its own intrinsics when it may change the results of other calculations as well
// (-ffast-math): comparing floats as vectors, and dividing lane by lane without a detour through the core registers.
#include <arm_neon.h>

inline uint32x4_t less(float32x4_t a, float32x4_t b)            // a < b
{
    uint32x4_t r;
    asm("vcgt.f32 %q0, %q2, %q1" : "=w"(r) : "w"(a), "w"(b));
    return r;
}

inline uint32x4_t notMore(float32x4_t a, float32x4_t b)         // a <= b
{
    uint32x4_t r;
    asm("vcge.f32 %q0, %q2, %q1" : "=w"(r) : "w"(a), "w"(b));
    return r;
}

inline float32x4_t divide(float32x4_t a, float32x4_t b)         // exact, unlike NEON's estimates
{
    register float32x4_t r asm("q0");
    register float32x4_t x asm("q1") = a;
    register float32x4_t y asm("q2") = b;
    asm("vdiv.f32 s0, s4, s8\n\t"
        "vdiv.f32 s1, s5, s9\n\t"
        "vdiv.f32 s2, s6, s10\n\t"
        "vdiv.f32 s3, s7, s11"
        : "=&w"(r) : "w"(x), "w"(y));
    return r;
}

inline uint32_t any(uint32x4_t v)                               // not 0 when a bit is set
{
    const uint32x2_t o = vorr_u32(vget_low_u32(v), vget_high_u32(v));
    uint32_t a, b;
    asm("vmov %0, %1, %P2" : "=r"(a), "=r"(b) : "w"(o));
    return a | b;
}

inline void lanes(uint32x4_t v, uint32_t (&out)[4])             // into core registers
{
    asm("vmov %0, %1, %e2" : "=r"(out[0]), "=r"(out[1]) : "w"(v));
    asm("vmov %0, %1, %f2" : "=r"(out[2]), "=r"(out[3]) : "w"(v));
}
