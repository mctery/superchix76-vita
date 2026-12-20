// The functions of the game that take most of the time while a track or the menu is loaded, written natively. They leave the same
// in the game's memory as the translated ones (checked with ../scripts/loadtime.py --out and --translated); translated=1 in
// sc76.cfg runs those instead.
#include "did3d.h"
#include "guestcode.h"
#include "pace.h"
#include "pictures.h"
#include "record.h"

#include <lib/file.h>
#include <lib/heap.h>
#include <platform/config.h>
#include <platform/log.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace port { uint32_t takeInputTime(); }                        // input.cpp

namespace sc76
{

void sub_417a30_guest(App* app, CPU& cpu);
void sub_43aef0_guest(App* app, CPU& cpu);
void sub_43b190_guest(App* app, CPU& cpu);
void sub_454be0_guest(App* app, CPU& cpu);
void sub_45b3a0(App* app, CPU& cpu);
void sub_45b520(App* app, CPU& cpu);
void sub_45b790(App* app, CPU& cpu);
void sub_45b7b0(App* app, CPU& cpu);
void sub_45b840(App* app, CPU& cpu);
void sub_45b8c0(App* app, CPU& cpu);
void sub_45b900(App* app, CPU& cpu);
void sub_45b960(App* app, CPU& cpu);
void sub_45b9c0(App* app, CPU& cpu);
void sub_45ba00(App* app, CPU& cpu);
void sub_45d200_guest(App* app, CPU& cpu);
void sub_462740(App* app, CPU& cpu);
void sub_462bc0_guest(App* app, CPU& cpu);
void sub_463e10_guest(App* app, CPU& cpu);
void sub_464450_guest(App* app, CPU& cpu);
void sub_46b390_guest(App* app, CPU& cpu);
void sub_46f2b0_guest(App* app, CPU& cpu);
void sub_46f480(App* app, CPU& cpu);
void sub_46f530(App* app, CPU& cpu);
void sub_4710f0(App* app, CPU& cpu);
void sub_471180(App* app, CPU& cpu);
void sub_4711c0(App* app, CPU& cpu);
void sub_472aa0_guest(App* app, CPU& cpu);
void sub_472e00(App* app, CPU& cpu);
void sub_474030(App* app, CPU& cpu);

namespace native
{

namespace
{

// ---- Memory --------------------------------------------------------------------------------------------------------

// The game's own malloc and free keep a list of all blocks, with the place in the source that made them, a guard word in front
// and behind, and write "new " or "free" all over the block.
struct Block { reg32 next, back, size, what; char source[16]; reg32 line, guard; };
const reg32 FirstBlock = 0x4f1a20, Guard = 0xabcdef, FreedGuard = 0x123456;

// The file name in the path of a source file. The program holds a few dozen such paths and allocates 60,000 blocks for a track.
struct Source { reg32 path; bool usable; char name[sizeof(Block::source)]; };

const Source& sourceOf(reg32 path)
{
    static Source s_sources[256];
    Source& s = s_sources[(path >> 2) % 256];
    if (s.path != path || path < 0x400000 || path >= 0x500000)      // a text of the program itself stays as it is
    {
        const char* name = strrchr(at<char>(path), '\\');
        memset(&s, 0, sizeof(s));
        s.path = path;
        s.usable = name && strlen(name + 1) < sizeof(s.name);
        if (s.usable)
            strcpy(s.name, name + 1);
    }
    return s;
}

void fill(uint8_t* to, uint32_t pattern, uint32_t size)
{
    const uint8x16_t v = vreinterpretq_u8_u32(vdupq_n_u32(pattern));
    for (; size >= 64; size -= 64, to += 64)
    {
        vst1q_u8(to, v);
        vst1q_u8(to + 16, v);
        vst1q_u8(to + 32, v);
        vst1q_u8(to + 48, v);
    }
    for (; size >= 16; size -= 16, to += 16)
        vst1q_u8(to, v);
    for (; size; --size, pattern = pattern >> 8 | pattern << 24)
        *to++ = uint8_t(pattern);
}

}

// 0x46b390: allocates (size, what, source file, line).
void sub_46b390(App* app, CPU& cpu)
{
    const reg32 size = arg(cpu, 1);
    if (!size)
        return ret(cpu, 0);
    const Source& source = sourceOf(arg(cpu, 3));
    if (!source.usable)
        return sub_46b390_guest(app, cpu);
    const reg32 address = win32::heap::allocate(size + sizeof(Block) + 4, false);
    Block* b = at<Block>(address);
    memcpy(b->source, source.name, sizeof(b->source));
    b->size = size;
    b->what = arg(cpu, 2);
    b->line = arg(cpu, 4);
    b->guard = Guard;
    uint8_t* const inside = reinterpret_cast<uint8_t*>(b + 1);
    fill(inside, 0x2077656e, size);
    memcpy(inside + size, &Guard, 4);
    b->next = word(FirstBlock);
    b->back = FirstBlock;
    at<Block>(b->next)->back = address;
    *at<reg32>(FirstBlock) = address;
    ret(cpu, address + sizeof(Block));
}

// 0x46b4a0: frees. The helper of the renderer may still read what a mesh is made of.
void sub_46b4a0(App*, CPU& cpu)
{
    did3d::settle();
    const reg32 address = arg(cpu, 1) - sizeof(Block);
    Block* b = at<Block>(address);
    uint8_t* const inside = reinterpret_cast<uint8_t*>(b + 1);
    if (b->guard == Guard && !memcmp(inside + b->size, &Guard, 4))
    {
        *at<reg32>(b->back) = b->next;
        at<Block>(b->next)->back = b->back;
        b->next = b->back = 0;
        fill(inside, 0x65657266, b->size);
        b->guard = FreedGuard;
        win32::heap::release(address);
    }
    ret(cpu);
}

// ---- Files ---------------------------------------------------------------------------------------------------------

// 0x46f2b0: reads from a stream (stream, where to, bytes). Most reads are a few bytes, and their file is in memory.
void sub_46f2b0(App* app, CPU& cpu)
{
    const reg32 stream = arg(cpu, 1), kind = word(stream), mode = word(stream + 4);
    if ((mode == 0 || mode == 3) && kind <= 1)
    {
        const reg32 file = word(stream + 0x10c), count = arg(cpu, 3);
        reg32 done = 0;
        if (*at<uint8_t>(file + 0xc) & 1)
            if (win32::File* const f = dynamic_cast<win32::File*>(app->getResource(word(file + 0x10))))
                if (f->readBuffered(at<void>(arg(cpu, 2)), count, &done))
                {
                    *at<reg32>(stream + 0x110) = f->seek(1, 0);
                    return ret(cpu, 1);
                }
    }
    sub_46f2b0_guest(app, cpu);
}

// ---- Pictures ------------------------------------------------------------------------------------------------------

namespace
{

// A pixel format of the game: bits, then the masks of alpha, red, green and blue.
struct Format { reg32 bits, alpha, red, green, blue; };

// Three bytes a pixel, red first or blue first.
bool threeBytes(const Format& f, bool* redFirst)
{
    *redFirst = f.red == 0xff;
    return f.bits == 24 && !f.alpha && f.green == 0xff00 && ((f.red == 0xff && f.blue == 0xff0000) || (f.red == 0xff0000 && f.blue == 0xff));
}

bool fourBytes(const Format& f) { return f.bits == 32 && f.red == 0xff0000 && f.green == 0xff00 && f.blue == 0xff && (!f.alpha || f.alpha == 0xff000000); }

// The game widens a channel with a table for its number of bits. For eight it changes nothing.
const reg32 Widen = 0x4f1170;

bool eightStaysEight()
{
    const reg32 table = word(Widen + 4 * 8);
    for (int i = 0; table && i < 256; ++i)
        if (*at<uint8_t>(table + i) != i)
            return false;
    return table != 0;
}

}

// 0x462bc0: converts the pixels of one level (from, its format, to, its format).
void sub_462bc0(App* app, CPU& cpu)
{
    const reg32 from = arg(cpu, 1), to = arg(cpu, 3), size = word(from + 8);
    const Format in = *at<Format>(arg(cpu, 2)), out = *at<Format>(arg(cpu, 4));
    if (!memcmp(&in, &out, sizeof(in)))
    {
        if (word(from + 0xc) != word(to + 0xc))
            memcpy(at<void>(word(to + 0xc)), at<void>(word(from + 0xc)), size);
        return ret(cpu, 1);
    }
    bool redFirst;
    if (!threeBytes(in, &redFirst) || !fourBytes(out) || !eightStaysEight())
        return sub_462bc0_guest(app, cpu);
    const uint8_t* s = at<uint8_t>(word(from + 0xc));
    uint8_t* d = at<uint8_t>(word(to + 0xc));
    const uint8_t alpha = out.alpha ? *at<uint8_t>(word(Widen)) : 0;        // what the table has for no bits at all
    uint32_t n = size / 3;
    const uint8x8_t a = vdup_n_u8(alpha);
    for (; n >= 16; n -= 16, s += 48, d += 64)
    {
        const uint8x16x3_t v = vld3q_u8(s);
        vst4q_u8(d, (uint8x16x4_t{ { redFirst ? v.val[2] : v.val[0], v.val[1], redFirst ? v.val[0] : v.val[2], vcombine_u8(a, a) } }));
    }
    for (; n; --n, s += 3, d += 4)
    {
        d[0] = redFirst ? s[2] : s[0];
        d[1] = s[1];
        d[2] = redFirst ? s[0] : s[2];
        d[3] = alpha;
    }
    ret(cpu, 1);
}

// 0x463e10: counts how often each alpha and each brightness occurs (pixels, level, format, counts). Pixels without any alpha do
// not count for the brightness.
void sub_463e10(App* app, CPU& cpu)
{
    const reg32 pixels = arg(cpu, 1), level = arg(cpu, 2), counts = arg(cpu, 4);
    const Format f = *at<Format>(arg(cpu, 3));
    bool redFirst;
    const bool three = threeBytes(f, &redFirst);
    if (!three && !(fourBytes(f) && f.alpha))
        return sub_463e10_guest(app, cpu);
    static uint32_t s_count[4][256], s_alpha[4][256];
    memset(s_count, 0, sizeof(s_count));
    memset(s_alpha, 0, sizeof(s_alpha));
    const uint8_t* s = at<uint8_t>(word(level + 0xc));
    reg32* const alpha = at<reg32>(counts + 0x10);
    reg32* const brightness = at<reg32>(counts + 0x420);
    enum { Batch = 256 };
    alignas(16) uint8_t mean[Batch + 16], opacity[Batch + 16];
    for (uint32_t left = pixels; left; )
    {
        const uint32_t n = std::min<uint32_t>(left, Batch);
        // The sum of the channels over three: 2 * 10923 / 65536, exact for sums up to 765.
        const int16x8_t thirdOf = vdupq_n_s16(10923);
        const auto third = [thirdOf](uint8x8_t a, uint8x8_t b, uint8x8_t c) -> uint8x8_t {
            return vmovn_u16(vreinterpretq_u16_s16(vqdmulhq_s16(vreinterpretq_s16_u16(vaddw_u8(vaddl_u8(a, b), c)), thirdOf)));
        };
        uint32_t i = 0;
        for (; i + 8 <= n; i += 8)
        {
            if (three)
            {
                const uint8x8x3_t v = vld3_u8(s + 3 * i);
                vst1_u8(mean + i, third(v.val[0], v.val[1], v.val[2]));
            }
            else
            {
                const uint8x8x4_t v = vld4_u8(s + 4 * i);
                vst1_u8(mean + i, third(v.val[0], v.val[1], v.val[2]));
                vst1_u8(opacity + i, v.val[3]);
            }
        }
        for (; i < n; ++i)
        {
            const uint8_t* p = s + (three ? 3 : 4) * i;
            mean[i] = uint8_t((p[0] + p[1] + p[2]) / 3);
            opacity[i] = three ? 0 : p[3];
        }
        // Four tables in turn: equal neighbours do not wait for each other.
        const auto count = [](const uint8_t* from) {
            uint32_t a, b;
            memcpy(&a, from, 4);
            memcpy(&b, from + 4, 4);
            ++s_count[0][a & 0xff];
            ++s_count[1][a >> 8 & 0xff];
            ++s_count[2][a >> 16 & 0xff];
            ++s_count[3][a >> 24];
            ++s_count[0][b & 0xff];
            ++s_count[1][b >> 8 & 0xff];
            ++s_count[2][b >> 16 & 0xff];
            ++s_count[3][b >> 24];
        };
        for (i = 0; i + 8 <= n; i += 8)
        {
            if (!three)
            {
                uint32_t a, b;
                memcpy(&a, opacity + i, 4);
                memcpy(&b, opacity + i + 4, 4);
                if (!(a | b))                                   // most pixels are either transparent or opaque
                {
                    s_alpha[0][0] += 8;
                    continue;
                }
                if ((a & b) != 0xffffffff)
                {
                    for (uint32_t k = i; k < i + 8; ++k)
                    {
                        ++s_alpha[k & 3][opacity[k]];
                        s_count[k & 3][mean[k]] += opacity[k] != 0;
                    }
                    continue;
                }
                s_alpha[0][255] += 8;
            }
            count(mean + i);
        }
        for (; i < n; ++i)
        {
            if (!three)
                ++s_alpha[0][opacity[i]];
            s_count[0][mean[i]] += three || opacity[i];
        }
        left -= n;
        s += (three ? 3 : 4) * n;
    }
    if (three)
        alpha[0] += pixels;
    for (int i = 0; i < 256; ++i)
    {
        if (!three)
            alpha[i] += s_alpha[0][i] + s_alpha[1][i] + s_alpha[2][i] + s_alpha[3][i];
        brightness[i] += s_count[0][i] + s_count[1][i] + s_count[2][i] + s_count[3][i];
    }
    ret(cpu, 1);
}

// 0x464450: puts a channel of a second picture into the alpha of the first (pixels, level, format, second level, its bits, mask).
void sub_464450(App* app, CPU& cpu)
{
    uint32_t n = arg(cpu, 1);
    const Format f = *at<Format>(arg(cpu, 3));
    if (!fourBytes(f) || !f.alpha || arg(cpu, 5) != 24 || arg(cpu, 6) != 0xff0000)
        return sub_464450_guest(app, cpu);
    uint8_t* d = at<uint8_t>(word(arg(cpu, 2) + 0xc));
    const uint8_t* s = at<uint8_t>(word(arg(cpu, 4) + 0xc));
    for (; n >= 16; n -= 16, s += 48, d += 64)
    {
        uint8x16x4_t v = vld4q_u8(d);
        v.val[3] = vld3q_u8(s).val[2];
        vst4q_u8(d, v);
    }
    for (; n; --n, s += 3, d += 4)
        d[3] = s[2];
    ret(cpu);
}

// 0x454be0: makes a picture of three bytes a pixel of a JPEG file (stream, where to put the picture).
void sub_454be0(App* app, CPU& cpu)
{
    const reg32 stream = arg(cpu, 1), result = arg(cpu, 2);
    if (word(stream) > 1)                                   // not a file
        return sub_454be0_guest(app, cpu);
    cpu.esp -= 20;
    const reg32 local = cpu.esp;
    call(app, cpu, sub_46f480, { stream, 0, 2 });           // to the end
    call(app, cpu, sub_46f530, { stream, local });          // where is that?
    call(app, cpu, sub_46f480, { stream, 0, 0 });
    const reg32 size = word(local), file = size ? win32::heap::allocate(size + 16, false) : 0;
    reg32 image = 0;
    port::pictures::Picture picture;
    if (size && call(app, cpu, sub_46f2b0, { stream, file, size }) && port::pictures::get(at<uint8_t>(file), size, &picture))
    {
        *at<Format>(local) = Format{ 24, 0, 0xff, 0xff00, 0xff0000 };
        image = call(app, cpu, sub_462740, { picture.width, picture.height, 1, local });
        if (image)
            memcpy(at<void>(word(word(image + 0x2c) + 0xc)), picture.pixels, picture.width * picture.height * 3);
    }
    if (file)
        win32::heap::release(file);
    if (!image)
        call(app, cpu, sub_46f480, { stream, 0, 0 });
    cpu.esp += 20;
    if (!image)                                             // damaged, or of a kind for the game's own library
        return sub_454be0_guest(app, cpu);
    *at<reg32>(result) = image;
    ret(cpu, 1);
}

// ---- The tree of sectors -------------------------------------------------------------------------------------------

namespace
{

// A node of the tree: the axis it divides (-1: a sector, the end of a branch), where, and the two halves.
struct Node { reg32 axis, where, low, high; };
const reg32 SectorNumber = 0x2c, SectorBox = 0xc, SectorMeshes = 0x24;
const reg32 FindSector = 0x43b1c0, TestLine = 0x434de0, LineFrom = 0x4dd144, LineTo = 0x4dd160;

// Goes through the sectors of a tree in order until visit returns 1.
template<class Visit> void walk(reg32 tree, Visit visit)
{
    reg32 waiting[50];
    int depth = 0;
    waiting[0] = 0;
    reg32 node = word(tree + 4);
    do
    {
        const Node* n = at<Node>(node);
        if (n->axis == ~0u)
        {
            if (visit(node) == 1)
                return;
            node = waiting[depth--];
        }
        else
        {
            waiting[++depth] = n->high;
            node = n->low;
        }
    }
    while (depth >= 0);
}

// 0x46d8f0: are both ends of a line beyond the same side of a box? By the signs of the differences, as the game has it.
inline float32x4_t three(const float* v) { return vcombine_f32(vld1_f32(v), vset_lane_f32(v[2], vdup_n_f32(0), 0)); }

inline bool beyond(const float* from, const float* to, const float* box)
{
    const float32x4_t a = three(from), b = three(to), low = three(box), high = three(box + 3);
    const uint32x4_t below = vandq_u32(vreinterpretq_u32_f32(vsubq_f32(low, a)), vreinterpretq_u32_f32(vsubq_f32(low, b)));
    const uint32x4_t above = vandq_u32(vreinterpretq_u32_f32(vsubq_f32(a, high)), vreinterpretq_u32_f32(vsubq_f32(b, high)));
    return any(vshrq_n_u32(vorrq_u32(below, above), 31)) != 0;
}

// While the shadows are read, the tree stays as it is and is asked 13,000 times for the sector with a number.
struct Sectors
{
    reg32 tree = 0;
    std::vector<std::pair<reg32, reg32>> byNumber;      // the first one in the tree's order for each number

    void read(reg32 t)
    {
        tree = t;
        byNumber.clear();
        walk(t, [this](reg32 sector) { byNumber.push_back({ word(sector + SectorNumber), sector }); return 2; });
        std::stable_sort(byNumber.begin(), byNumber.end(), [](const std::pair<reg32, reg32>& a, const std::pair<reg32, reg32>& b) { return a.first < b.first; });
    }
    reg32 find(reg32 number) const
    {
        const auto it = std::lower_bound(byNumber.begin(), byNumber.end(), number, [](const std::pair<reg32, reg32>& a, reg32 n) { return a.first < n; });
        return it != byNumber.end() && it->first == number ? it->second : 0;
    }
} s_sectors;

bool s_readingShadows = false;

}

// 0x48a930: calls a function for the sectors of a tree until it returns 1 (tree, function, two arguments for it).
void sub_48a930(App* app, CPU& cpu)
{
    const reg32 tree = arg(cpu, 1), function = arg(cpu, 2), a = arg(cpu, 3), b = arg(cpu, 4);
    if (function == FindSector)
    {
        const reg32 number = word(a);
        walk(tree, [number, b](reg32 sector) {
            if (word(sector + SectorNumber) != number)
                return 2;
            *at<reg32>(b) = sector;
            return 1;
        });
    }
    else if (function == TestLine)
    {
        // Most sectors are nowhere near the line; the game's function looks into the others.
        walk(tree, [app, &cpu, a, b](reg32 sector) {
            if (!word(sector + SectorMeshes) || beyond(at<float>(word(LineFrom)), at<float>(word(LineTo)), at<float>(sector + SectorBox)))
                return 2;
            return int(callAddress(app, cpu, TestLine, { sector, a, b }));
        });
    }
    else
        walk(tree, [app, &cpu, function, a, b](reg32 sector) { return int(callAddress(app, cpu, function, { sector, a, b })); });
    ret(cpu, 1);
}

// 0x43b190: the sector of a tree with a number (tree, number).
void sub_43b190(App* app, CPU& cpu)
{
    if (!s_readingShadows)
        return sub_43b190_guest(app, cpu);
    const reg32 tree = arg(cpu, 1);
    if (s_sectors.tree != tree)
        s_sectors.read(tree);
    ret(cpu, s_sectors.find(arg(cpu, 2)));
}

// 0x43aef0: reads the shadows of a track from its file.
void sub_43aef0(App* app, CPU& cpu)
{
    s_readingShadows = true;
    s_sectors.tree = 0;
    sub_43aef0_guest(app, cpu);
    s_readingShadows = false;
}

// ---- Meshes --------------------------------------------------------------------------------------------------------

// 0x45d200: the material with a name, or none (name, where to put it). The game goes through all of them, up to 600,000 names
// for a track, and compares each without regard to case.
void sub_45d200(App* app, CPU& cpu)
{
    const reg32 Count = 0x4f0c8c, Materials = 0x4f0e9c, Name = 0xc, Locale = 0x4f451c;
    if (word(Locale))                                       // other rules for the case of letters than plain ASCII
        return sub_45d200_guest(app, cpu);
    const auto small = [](uint8_t c) -> uint8_t { return c >= 'A' && c <= 'Z' ? uint8_t(c + 32) : c; };
    const uint8_t* const wanted = at<uint8_t>(arg(cpu, 1));
    const uint8_t first = small(wanted[0]);
    const reg32* const materials = at<reg32>(word(Materials));
    const reg32 count = word(Count);
    reg32 found = 0;
    for (reg32 i = 0; i < count && !found; ++i)
    {
        const reg32 name = materials[i] ? word(materials[i] + Name) : 0;
        if (!name || small(*at<uint8_t>(name)) != first)
            continue;
        const uint8_t* text = at<uint8_t>(name);
        int k = 0;
        while (small(text[k]) == small(wanted[k]) && text[k])
            ++k;
        if (small(text[k]) == small(wanted[k]))
            found = materials[i];
    }
    *at<reg32>(arg(cpu, 2)) = found;
    ret(cpu, found != 0);
}

// 0x472aa0: the faces of a mesh that have one material become a part of their own (mesh, material). Corners that share a point and
// its texture coordinates share a vertex; the game compares each corner with all vertices it has made so far, here only with
// those of the same point.
void sub_472aa0(App* app, CPU& cpu)
{
    const reg32 mesh = arg(cpu, 1), material = arg(cpu, 2);
    call(app, cpu, sub_45b3a0, { ~0u, ~0u, ~0u });
    const reg32 entry = call(app, cpu, sub_474030, { material });
    if (!word(entry + 4))
    {
        const reg32 made = call(app, cpu, sub_472e00, { word(entry) });
        *at<reg32>(entry + 4) = made;
        if (!made)
            return ret(cpu, 0);
    }
    call(app, cpu, sub_45b790, { word(entry + 4) });
    const int textures = int(word(word(entry + 4) + 0x1c));
    for (int i = 0; i < textures; ++i)
        call(app, cpu, sub_45b840, {});
    const reg32 list = call(app, cpu, sub_4710f0, { ~0u, 0x20, ~0u });
    if (!list)
        return ret(cpu, 0);
    // For each point of the mesh the first and the last of its vertices, for each vertex the next one of its point.
    static std::vector<int32_t> s_first, s_last, s_next;
    std::fill(s_first.begin(), s_first.end(), -1);
    s_next.clear();
    const reg32 normals = word(mesh + 0x18), points = word(mesh + 8);
    reg32 face = word(mesh + 0x20);
    for (int f = 0; f < int(word(mesh + 0x1c)); ++f, face += 0x28)
    {
        if (word(face) != material)
            continue;
        reg32 corners[3];
        for (int k = 0; k < 3; ++k)
        {
            const reg32 point = word(face + 4 + 4 * k);
            const auto coordinates = [mesh, face, k](int i) -> reg32 { return word(mesh + 0x10 + 4 * i) + 8 * word(face + 0x10 + 4 * k + 12 * i); };
            if (point >= s_first.size())
            {
                s_first.resize(point + 1024, -1);
                s_last.resize(s_first.size());
            }
            int found = s_first[point];
            for (; found >= 0; found = s_next[found])
            {
                const reg32 made = word(list) + word(list + 0xc) * reg32(found);
                int i = 0;
                for (; i < textures; ++i)
                {
                    const float *a = at<float>(coordinates(i)), *b = at<float>(made + 0x10 + 8 * i);
                    if (a[0] < b[0] || a[0] > b[0] || a[1] < b[1] || a[1] > b[1])
                        break;
                }
                if (i == textures)
                    break;
            }
            if (found >= 0)
            {
                corners[k] = reg32(found);
                continue;
            }
            const reg32 vertex = call(app, cpu, sub_45b7b0, {}), place = points + 12 * point;
            call(app, cpu, sub_45b8c0, { vertex, word(place), word(place + 4), word(place + 8) });
            call(app, cpu, sub_45b900, { vertex, 0xff000000 });
            for (int i = 0; i < textures; ++i)
                call(app, cpu, sub_45b9c0, { vertex, reg32(i), word(coordinates(i)), word(coordinates(i) + 4) });
            if (normals)
                call(app, cpu, sub_45b960, { vertex, word(normals + 12 * point), word(normals + 12 * point + 4), word(normals + 12 * point + 8) });
            const reg32 made = call(app, cpu, sub_4711c0, { list });
            if (!made)
                return ret(cpu, 0);
            *at<reg32>(made) = point;
            memcpy(at<void>(made + 4), at<void>(place), 12);
            for (int i = 0; i < textures; ++i)
                memcpy(at<void>(made + 0x10 + 8 * i), at<void>(coordinates(i)), 8);
            const int number = int(s_next.size());
            s_next.push_back(-1);
            if (s_first[point] < 0)
                s_first[point] = number;
            else
                s_next[s_last[point]] = number;
            s_last[point] = number;
            corners[k] = vertex;
        }
        call(app, cpu, sub_45ba00, { corners[0] & 0xffff, corners[1] & 0xffff, corners[2] & 0xffff });
    }
    cpu.esp -= 4;
    const reg32 local = cpu.esp;
    *at<reg32>(local) = list;
    call(app, cpu, sub_471180, { local });
    cpu.esp += 4;
    call(app, cpu, sub_45b520, {});
    ret(cpu, 1);
}

// ---- The start of a race -------------------------------------------------------------------------------------------

// 0x417a30: the first time a race starts after loading, the game flies along the track, about 60 pictures from one point of the
// road to the next. That puts every texture into the memory of the graphics card and works out the colours in which the lamps
// and the sun light each mesh, so that nothing of it is left for the race. The port lets it do all this without showing the
// pictures, which would take the player a second or two. track_survey=1 in sc76.cfg shows them (tests).
void sub_417a30(App* app, CPU& cpu)
{
    const bool hidden = !pf::Config::getBool("track_survey", false);
    did3d::hide(hidden);
    sub_417a30_guest(app, cpu);
    did3d::hide(false);
    if (!hidden || port::recording())
        return;
    port::pace::stop();
    port::takeInputTime();                  // it was read before all this: the next picture does not answer it
}

}

}
