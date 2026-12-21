// Raw deflate (RFC 1951), for the cabinets of the CD (install.cpp). Small and plain: the files of the game are 24 MB in all.
#include "inflate.h"

#include <cstring>

namespace port
{

namespace
{

struct Huffman
{
    uint16_t count[16];     // codes of each length
    uint16_t symbol[320];   // symbols ordered by code
};

struct Reader
{
    const uint8_t* in;
    size_t size, at = 0;
    uint32_t bits = 0, held = 0;
    bool error = false;

    uint32_t get(int n)
    {
        while (held < uint32_t(n))
        {
            if (at >= size)
            {
                error = true;
                return 0;
            }
            bits |= uint32_t(in[at++]) << held;
            held += 8;
        }
        const uint32_t value = bits & ((1u << n) - 1);
        bits >>= n;
        held -= n;
        return value;
    }

    bool atEnd() const { return at >= size; }
};

bool build(Huffman& h, const uint8_t* lengths, int n)
{
    memset(h.count, 0, sizeof(h.count));
    for (int i = 0; i < n; ++i)
        ++h.count[lengths[i]];
    if (h.count[0] == n)
        return true;
    int left = 1;
    for (int len = 1; len < 16; ++len)
    {
        left = 2 * left - h.count[len];
        if (left < 0)
            return false;
    }
    uint16_t offset[16];
    offset[1] = 0;
    for (int len = 1; len < 15; ++len)
        offset[len + 1] = uint16_t(offset[len] + h.count[len]);
    for (int i = 0; i < n; ++i)
        if (lengths[i])
            h.symbol[offset[lengths[i]]++] = uint16_t(i);
    return true;
}

int decode(Reader& r, const Huffman& h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; ++len)
    {
        code |= int(r.get(1));
        if (r.error)
            return -1;
        const int count = h.count[len];
        if (code - count < first)
            return h.symbol[index + code - first];
        index += count;
        first = (first + count) << 1;
        code <<= 1;
    }
    return -1;
}

const uint16_t LengthBase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
const uint8_t LengthExtra[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
const uint16_t DistanceBase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
                                    4097, 6145, 8193, 12289, 16385, 24577 };
const uint8_t DistanceExtra[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

bool codes(Reader& r, std::vector<uint8_t>& out, const Huffman& lengths, const Huffman& distances)
{
    for (;;)
    {
        const int symbol = decode(r, lengths);
        if (symbol < 0)
            return false;
        if (symbol < 256)
            out.push_back(uint8_t(symbol));
        else if (symbol == 256)
            return true;
        else
        {
            const int l = symbol - 257;
            if (l >= 29)
                return false;
            const uint32_t length = LengthBase[l] + r.get(LengthExtra[l]);
            const int d = decode(r, distances);
            if (d < 0 || d >= 30)
                return false;
            const uint32_t distance = DistanceBase[d] + r.get(DistanceExtra[d]);
            if (r.error || distance > out.size())
                return false;
            const size_t from = out.size() - distance;
            for (uint32_t i = 0; i < length; ++i)
                out.push_back(out[from + i]);
        }
    }
}

bool stored(Reader& r, std::vector<uint8_t>& out)
{
    r.bits = 0;
    r.held = 0;
    if (r.at + 4 > r.size)
        return false;
    const uint32_t length = r.in[r.at] | r.in[r.at + 1] << 8, check = r.in[r.at + 2] | r.in[r.at + 3] << 8;
    r.at += 4;
    if ((length ^ 0xffff) != check || r.at + length > r.size)
        return false;
    out.insert(out.end(), r.in + r.at, r.in + r.at + length);
    r.at += length;
    return true;
}

bool fixed(Reader& r, std::vector<uint8_t>& out)
{
    static Huffman lengths, distances;
    static bool made = false;
    if (!made)
    {
        uint8_t l[288];
        memset(l, 8, 144);
        memset(l + 144, 9, 112);
        memset(l + 256, 7, 24);
        memset(l + 280, 8, 8);
        build(lengths, l, 288);
        memset(l, 5, 30);
        build(distances, l, 30);
        made = true;
    }
    return codes(r, out, lengths, distances);
}

bool dynamic(Reader& r, std::vector<uint8_t>& out)
{
    static const uint8_t order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
    const int nlen = int(r.get(5)) + 257, ndist = int(r.get(5)) + 1, ncode = int(r.get(4)) + 4;
    if (r.error || nlen > 286 || ndist > 30)
        return false;
    uint8_t l[320] = {};
    for (int i = 0; i < ncode; ++i)
        l[order[i]] = uint8_t(r.get(3));
    Huffman lengths, distances;
    if (r.error || !build(lengths, l, 19))
        return false;
    for (int i = 0; i < nlen + ndist; )
    {
        int symbol = decode(r, lengths);
        if (symbol < 0)
            return false;
        if (symbol < 16)
        {
            l[i++] = uint8_t(symbol);
            continue;
        }
        uint8_t value = 0;
        int repeat;
        if (symbol == 16)
        {
            if (i == 0)
                return false;
            value = l[i - 1];
            repeat = 3 + int(r.get(2));
        }
        else if (symbol == 17)
            repeat = 3 + int(r.get(3));
        else
            repeat = 11 + int(r.get(7));
        if (r.error || i + repeat > nlen + ndist)
            return false;
        while (repeat--)
            l[i++] = value;
    }
    if (!build(lengths, l, nlen) || !build(distances, l + nlen, ndist))
        return false;
    return codes(r, out, lengths, distances);
}

}

bool inflateRaw(const uint8_t* in, size_t size, std::vector<uint8_t>& out)
{
    Reader r{ in, size };
    for (;;)
    {
        // The cabinets end a chunk with an empty stored block (a flush), not with a last block.
        if (r.atEnd() && r.held < 3)
            return true;
        const uint32_t last = r.get(1), type = r.get(2);
        if (r.error)
            return false;
        const bool good = type == 0 ? stored(r, out) : type == 1 ? fixed(r, out) : type == 2 ? dynamic(r, out) : false;
        if (!good || r.error)
            return false;
        if (last)
            return true;
    }
}

}
