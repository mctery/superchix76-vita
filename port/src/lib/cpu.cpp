#include <cpu.h>
#include <platform/log.h>
#include <platform/time.h>
#include <cstring>

namespace x86
{

void assertFail(const char* expression, const char* file, int line)
{
    pf::logError("assertion failed: %s (%s:%d)", expression, file, line);
#ifndef NFSU_ASSERT_SOFT
    __builtin_trap();
#endif
}

void fpuCallMismatch(CPU& cpu, reg32 expected, uint32_t site)
{
    static uint32_t logged[64];
    static uint32_t loggedCount = 0;
    bool known = false;
    for (uint32_t i = 0; i < loggedCount && !known; ++i)
        known = logged[i] == site;
    if (!known && loggedCount < 64)
    {
        logged[loggedCount++] = site;
        pf::logError("x87 depth %u after the indirect call at 0x%08x, expected %d: corrected", cpu.fpu.count, site,
                     int(expected));
    }
    if (expected > 8)
        return;
    while (cpu.fpu.count < expected)
        cpu.fpu.push(Float(0.0));
    cpu.fpu.count = expected;
}

void flagAuditFail(CPU& cpu, reg32 flags, uint32_t site)
{
    static uint32_t logged[256];
    static uint32_t loggedCount = 0;
    bool known = false;
    for (uint32_t i = 0; i < loggedCount && !known; ++i)
        known = logged[i] == site;
    if (!known && loggedCount < 256)
    {
        logged[loggedCount++] = site;
        static const char* const names[] = {"cf", "pf", "af", "zf", "sf", "of", "c0c2c3"};
        char text[40] = "";
        for (int i = 0; i < 7; ++i)
        {
            if (cpu.flagsUnknown & flags & (1u << i))
            {
                strcat(text, " ");
                strcat(text, names[i]);
            }
        }
        pf::logError("flag audit: 0x%08x reads flags that were not stored:%s", site, text);
    }
}

void guestTrap(uint32_t address, const char* reason)
{
    pf::logError("guest trap at 0x%08x: %s", address, reason);
    __builtin_trap();
}

extern const uint32_t TimestampMhz = 500;

void CPU::rdtsc()
{
    edx_eax = pf::ticksUs() * TimestampMhz;
}

void CPU::rdtscLow()
{
    eax = pf::ticksUsLow() * TimestampMhz;
}

void CPU::cpuid()
{
    const reg32 leaf = eax;
    if (leaf == 0)
    {
        eax = 1;
        ebx = 0x756e6547;
        edx = 0x49656e69;
        ecx = 0x6c65746e;
        return;
    }
    if (leaf >= 0x80000000)
    {
        eax = leaf == 0x80000000 ? 0x80000000 : 0;
        ebx = 0;
        ecx = 0;
        edx = 0;
        return;
    }
    eax = 0x0651;
    ebx = 0x0000;
    ecx = 0x0000;
    edx = 0x008001bf;
}

static const reg32 EnvironmentSize = 28;

static void putWord(reg8* memory, reg32 offset, reg32 value)
{
    memcpy(memory + offset, &value, 4);
}

static reg32 getWord(const reg8* memory, reg32 offset)
{
    reg32 value;
    memcpy(&value, memory + offset, 4);
    return value;
}

void FPU::storeEnvironment(reg8* memory)
{
    const reg32 top = (8 - (count & 7)) & 7;
    reg32 tag = 0xffff;
    for (reg32 i = 0; i < count && i < 8; ++i)
        tag &= ~(3u << (2 * ((top + i) & 7)));
    putWord(memory, 0, 0xffff0000u | control.word);
    putWord(memory, 4, 0xffff0000u | (status.word & ~0x3800u) | (top << 11));
    putWord(memory, 8, 0xffff0000u | tag);
    for (reg32 offset = 12; offset < EnvironmentSize; offset += 4)
        putWord(memory, offset, 0);
    control.word |= 0x3f;
}

void FPU::loadEnvironment(const reg8* memory)
{
    control.word = reg16(getWord(memory, 0));
    status.word = reg16(getWord(memory, 4) & ~0x3800u);
}

void FPU::save(reg8* memory)
{
    storeEnvironment(memory);
    for (reg32 i = 0; i < 8; ++i)
    {
        const IEEEf80 value{double(st(int(i)))};
        memcpy(memory + EnvironmentSize + 10 * i, &value.data, 10);
    }
    init();
}

void FPU::restore(const reg8* memory)
{
    loadEnvironment(memory);
    const reg32 tag = getWord(memory, 8) & 0xffff;
    const reg32 top = (getWord(memory, 4) >> 11) & 7;
    reg32 depth = 0;
    while (depth < 8 && ((tag >> (2 * ((top + depth) & 7))) & 3) != 3)
        ++depth;
    count = depth;
    for (reg32 i = 0; i < 8; ++i)
    {
        IEEEf80Data data;
        memcpy(&data, memory + EnvironmentSize + 10 * i, 10);
        st(int(i)) = Float(double(IEEEf80(data)));
    }
}

}

extern "C" void convert80x64(const x86::IEEEf80Data *fp80, double *fp64)
{
    uint64_t mantissa = uint64_t(uint16_t(fp80->data1))
                      | (uint64_t(uint16_t(fp80->data2)) << 16)
                      | (uint64_t(uint16_t(fp80->data3)) << 32)
                      | (uint64_t(uint16_t(fp80->data4)) << 48);
    uint16_t expSign  = uint16_t(fp80->data5);
    uint32_t sign     = (expSign >> 15) & 1;
    uint32_t exp80    = expSign & 0x7FFF;

    uint64_t result;

    if (exp80 == 0)
    {
        result = uint64_t(sign) << 63;
    }
    else if (exp80 == 0x7FFF)
    {
        uint64_t frac64 = mantissa & 0x7FFFFFFFFFFFFFFFULL;
        uint64_t frac52 = frac64 >> 11;
        if (frac52 == 0 && (mantissa & 0x7FFFFFFFFFFFFFFFULL) != 0)
            frac52 = 1;
        result = (uint64_t(sign) << 63)
               | (uint64_t(0x7FF) << 52)
               | frac52;
    }
    else
    {
        int32_t unbiased = int32_t(exp80) - 16383;

        if (unbiased > 1023)
        {
            result = (uint64_t(sign) << 63) | (uint64_t(0x7FF) << 52);
        }
        else if (unbiased < -1022)
        {
            result = uint64_t(sign) << 63;
        }
        else
        {
            uint32_t exp64 = uint32_t(unbiased + 1023);
            uint64_t frac52 = (mantissa >> 11) & 0x000FFFFFFFFFFFFFULL;
            result = (uint64_t(sign) << 63)
                   | (uint64_t(exp64) << 52)
                   | frac52;
        }
    }

    memcpy(fp64, &result, sizeof(result));
}

extern "C" void convert64x80(const double *fp64, x86::IEEEf80Data *fp80)
{
    uint64_t bits;
    memcpy(&bits, fp64, sizeof(bits));

    uint32_t sign   = uint32_t(bits >> 63);
    uint32_t exp64  = uint32_t((bits >> 52) & 0x7FF);
    uint64_t frac52 = bits & 0x000FFFFFFFFFFFFFULL;

    uint16_t expSign;
    uint64_t mantissa;

    if (exp64 == 0)
    {
        if (frac52 == 0)
        {
            expSign  = uint16_t(sign << 15);
            mantissa = 0;
        }
        else
        {
            int shift = 0;
            uint64_t m = frac52;
            while ((m & (uint64_t(1) << 52)) == 0)
            {
                m <<= 1;
                shift++;
            }
            int32_t unbiased = -1022 - shift;
            uint32_t exp80 = uint32_t(unbiased + 16383);
            expSign  = uint16_t((sign << 15) | exp80);
            mantissa = m << 11;
        }
    }
    else if (exp64 == 0x7FF)
    {
        expSign = uint16_t((sign << 15) | 0x7FFF);
        if (frac52 == 0)
        {
            mantissa = uint64_t(1) << 63;
        }
        else
        {
            mantissa = (uint64_t(1) << 63) | (frac52 << 11);
            if ((mantissa & 0x7FFFFFFFFFFFFFFFULL) == 0)
                mantissa |= 1;
        }
    }
    else
    {
        int32_t unbiased = int32_t(exp64) - 1023;
        uint32_t exp80   = uint32_t(unbiased + 16383);
        expSign  = uint16_t((sign << 15) | exp80);
        mantissa = (uint64_t(1) << 63) | (frac52 << 11);
    }

    fp80->data1 = x86::reg16(uint16_t(mantissa));
    fp80->data2 = x86::reg16(uint16_t(mantissa >> 16));
    fp80->data3 = x86::reg16(uint16_t(mantissa >> 32));
    fp80->data4 = x86::reg16(uint16_t(mantissa >> 48));
    fp80->data5 = x86::reg16(expSign);
}
