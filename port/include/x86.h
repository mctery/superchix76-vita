#ifndef X86_H_
#define X86_H_

#include    <cstdint>
#include    <cstdlib>

namespace x86
{

__attribute__((cold)) void assertFail(const char* expression, const char* file, int line);
[[noreturn]] void guestTrap(uint32_t address, const char* reason);

}

#define RC_ASSERT(x)                                              \
    do { if (__builtin_expect(!(x), 0)) ::x86::assertFail(#x, __FILE__, __LINE__); } while (0)
#define RC_USE(x)             \
    (void)x


namespace x86
{

typedef uint8_t reg8;
typedef uint16_t reg16;
typedef uint32_t reg32;
typedef uint64_t reg64;

typedef int8_t sreg8;
typedef int16_t sreg16;
typedef int32_t sreg32;
typedef int64_t sreg64;

struct CPU;
struct FPU;

inline bool parity8(reg8 value)
{
    return (0x6996u >> ((value ^ (value >> 4)) & 15)) & 1;
}

__attribute__((cold)) void fpuCallMismatch(CPU& cpu, reg32 expected, uint32_t site);

}

#define RC_FPU_CALL(cpu, expected, site)                                                      \
    do { if (__builtin_expect((cpu).fpu.count != (expected), 0)) ::x86::fpuCallMismatch((cpu), (expected), (site)); } \
    while (0)

namespace x86
{

__attribute__((cold)) void flagAuditFail(CPU& cpu, reg32 flags, uint32_t site);

}

#define RC_FLAG_AUDIT(cpu, flags, site)                                                                  \
    do { if (__builtin_expect(((cpu).flagsUnknown & (flags)) != 0, 0)) ::x86::flagAuditFail((cpu), (flags), (site)); } \
    while (0)

#endif
