#include <fpu.h>
#include <platform/log.h>
#include <cfloat>
#include <cstdint>
#include <cstring>

namespace x86
{

namespace
{

int s_checked = 0;
int s_failures = 0;
uint64_t s_random = 0x9e3779b97f4a7c15ull;

uint64_t toBits(double value) { uint64_t bits; memcpy(&bits, &value, sizeof(bits)); return bits; }
double fromBits(uint64_t bits) { double value; memcpy(&value, &bits, sizeof(value)); return value; }

uint64_t nextRandom()
{
    s_random ^= s_random << 13;
    s_random ^= s_random >> 7;
    s_random ^= s_random << 17;
    return s_random;
}

void check(double value)
{
    for (reg32 mode = 0; mode < 4; ++mode)
    {
        volatile double input = value;
        volatile reg32 inputMode = mode;
        const double expected = roundIntegralLibm(input, inputMode);
        const double actual = roundIntegral(input, inputMode);
        ++s_checked;
        if (toBits(actual) != toBits(expected) && ++s_failures <= 20)
        {
            pf::logError("fpu self-test mode %u: %.17g (%016llx) gave %016llx, libm %016llx", unsigned(mode), value,
                         (unsigned long long)toBits(value), (unsigned long long)toBits(actual),
                         (unsigned long long)toBits(expected));
        }
    }
    volatile double input = value;
    const double truncated = trunc(input);
    const bool inRange = (uint32_t(toBits(truncated) >> 32) & 0x7fffffffu) < (uint32_t(1023 + 63) << 20);
    const volatile int64_t expected = inRange ? int64_t(truncated) : INT64_MIN;
    const int64_t actual = truncInteger64(input);
    ++s_checked;
    if (actual != expected && ++s_failures <= 20)
    {
        pf::logError("fpu self-test truncation: %.17g (%016llx) gave %lld, libm %lld", value,
                     (unsigned long long)toBits(value), (long long)actual, (long long)expected);
    }
}

void checkAround(double value)
{
    const double below = nextafter(value, 0.0);
    const double above = nextafter(value, INFINITY);
    check(value); check(-value);
    check(below); check(-below);
    check(above); check(-above);
}

}

void fpuSelfTest()
{
    static const double s_edges[] = {
        0.0, DBL_TRUE_MIN, 0x1p-1060, DBL_MIN, 0x1p-60, 0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 2.5, 3.5,
        0.49999999999999994, 123.456, 1e6 + 0.5, 1e9 + 0.5,
        0x1p30 + 0.5, 0x1p31 - 1.5, 0x1p31 - 1.0, 0x1p31 - 0.5, 0x1p31, 0x1p31 + 0.5, 0x1p32 + 0.5,
        0x1p51 + 0.5, 0x1p51 + 1.5, 0x1p52 - 1.5, 0x1p52 - 0.5, 0x1p52, 0x1p52 + 1.0, 0x1p53, 0x1p63, 1e300, DBL_MAX,
    };
    for (double value : s_edges)
        checkAround(value);
    check(INFINITY);
    check(-INFINITY);
    check(fromBits(0x7ff8000000000000ull));
    check(fromBits(0xfff8000000001234ull));
    check(fromBits(0x7ff0000000000001ull));
    for (int i = -2048; i <= 2048; ++i)
    {
        check(i * 0.25);
        check(i + 0.5);
    }
    for (int i = 0; i < 8192; ++i)
    {
        check(fromBits(nextRandom()));
        const uint64_t r = nextRandom();
        check(fromBits((r & 0x800fffffffffffffull) | ((1023 - 64 + (r >> 57)) << 52)));
        const uint64_t s = nextRandom();
        check(double(int64_t(s) >> 30) + double((s >> 3) & 7) * 0.125);
    }
    for (int i = 0; i < 1024; ++i)
        check(fromBits(nextRandom() & 0x800fffffffffffffull));

    if (s_failures == 0)
        pf::logInfo("fpu self-test passed (%d roundings and truncations)", s_checked);
    else
        pf::logError("fpu self-test: %d of %d roundings and truncations differ from libm", s_failures, s_checked);
}

}
