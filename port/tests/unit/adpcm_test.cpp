#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
typedef uint8_t BYTE; typedef uint32_t DWORD;
namespace before {
const int s_steps[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73,
    80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724,
    796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
    29794, 32767 };
const int s_indexSteps[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

struct Channel
{
    int value, index;
    int16_t next(int code)
    {
        const int step = s_steps[index];
        int d = step >> 3;
        if (code & 1) d += step >> 2;
        if (code & 2) d += step >> 1;
        if (code & 4) d += step;
        value = std::min(32767, std::max(-32768, code & 8 ? value - d : value + d));
        index = std::min(88, std::max(0, index + s_indexSteps[code & 7]));
        return int16_t(value);
    }
};

// One block of bytes (the last one may be short); returns the sample frames written to out.
DWORD decodeBlock(const BYTE* in, DWORD bytes, int channels, int16_t* out, DWORD capacity)
{
    Channel c[2];
    if (bytes < 4u * channels || !capacity)
        return 0;
    for (int i = 0; i < channels; ++i)
    {
        c[i].value = int16_t(in[4 * i] | in[4 * i + 1] << 8);
        c[i].index = std::min<int>(in[4 * i + 2], 88);
        out[i] = int16_t(c[i].value);
    }
    DWORD frames = 1;
    for (DWORD at = 4u * channels; at + 4u * channels <= bytes && frames < capacity; at += 4u * channels)
    {
        const DWORD n = std::min<DWORD>(8, capacity - frames);
        for (int i = 0; i < channels; ++i)
            for (DWORD k = 0; k < 8; ++k)
            {
                const int code = in[at + 4 * i + k / 2] >> (k & 1 ? 4 : 0) & 15;
                const int16_t s = c[i].next(code);
                if (k < n)
                    out[(frames + k) * channels + i] = s;
            }
        frames += n;
    }
    return frames;
}
}
namespace after {
const int s_steps[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73,
    80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724,
    796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
    29794, 32767 };
const int s_indexSteps[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

// What a code does at each step: the change of the value, times 256, plus the next step.
struct Codes
{
    int32_t entry[89 * 16];
    Codes()
    {
        for (int index = 0; index < 89; ++index)
            for (int code = 0; code < 16; ++code)
            {
                const int step = s_steps[index];
                int d = step >> 3;
                if (code & 1) d += step >> 2;
                if (code & 2) d += step >> 1;
                if (code & 4) d += step;
                entry[index * 16 + code] = (code & 8 ? -d : d) * 256 + std::min(88, std::max(0, index + s_indexSteps[code & 7]));
            }
    }
};
const Codes s_codes;

struct Channel
{
    int32_t value, index;
    int16_t next(uint32_t code)
    {
        const int32_t e = s_codes.entry[index * 16 + int32_t(code)];
        value = saturate(value + (e >> 8));
        index = e & 0xff;
        return int16_t(value);
    }
    static int32_t saturate(int32_t v)
    {
#ifdef __ARM_FEATURE_SAT
        return __ssat(v, 16);
#else
        return std::min(32767, std::max(-32768, v));
#endif
    }
};

// One block of bytes (the last one may be short); returns the sample frames written to out.
DWORD decodeBlock(const BYTE* in, DWORD bytes, int channels, int16_t* out, DWORD capacity)
{
    Channel c[2];
    if (bytes < 4u * channels || !capacity)
        return 0;
    for (int i = 0; i < channels; ++i)
    {
        c[i].value = int16_t(in[4 * i] | in[4 * i + 1] << 8);
        c[i].index = std::min<int>(in[4 * i + 2], 88);
        out[i] = int16_t(c[i].value);
    }
    DWORD frames = 1;
    for (DWORD at = 4u * channels; at + 4u * channels <= bytes && frames < capacity; at += 4u * channels)
    {
        const DWORD n = std::min<DWORD>(8, capacity - frames);
        for (int i = 0; i < channels; ++i)
        {
            uint32_t codes;                             // eight, the first in the lowest bits
            memcpy(&codes, in + at + 4 * i, 4);
            Channel channel = c[i];
            int16_t* to = out + frames * channels + i;
            for (DWORD k = 0; k < n; ++k, codes >>= 4, to += channels)
                *to = channel.next(codes & 15);
            c[i] = channel;
        }
        frames += n;
    }
    return frames;
}
}
int main()
{
    static BYTE in[4096]; static int16_t a[20000], b[20000]; long blocks = 0;
    for (int round = 0; round < 60000; ++round)
    {
        for (BYTE& x : in) x = BYTE(rand() >> 7);
        if (round % 3 == 0) for (BYTE& x : in) x |= 0x77;          // runs into the limits
        const int channels = 1 + rand() % 2; const DWORD bytes = rand() % 2049, capacity = rand() % 5 ? 10000 / channels : rand() % 3000;
        memset(a, 0x55, sizeof(a)); memset(b, 0x55, sizeof(b));
        const DWORD x = before::decodeBlock(in, bytes, channels, a, capacity), y = after::decodeBlock(in, bytes, channels, b, capacity);
        if (x != y || memcmp(a, b, sizeof(a))) { printf("differs: round %d, %d channels, %u bytes, room %u: %u %u\n", round, channels, bytes, capacity, x, y); return 1; }
        ++blocks;
    }
    printf("%ld blocks the same\n", blocks);
}
