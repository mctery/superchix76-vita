// Functions of the game's own work in a race, written natively for 60 pictures a second: the shapes the cars collide with, matrices,
// the list of objects the game goes through for every picture, the marks of the tyres and the lights near the cars. Each gives the
// same results as the translated code, compared picture by picture with tests/ab.sh. The order of the operations is that of the x87
// code, so that the roundings are the same.
#include "guestcode.h"
#include "neon.h"

#include <cmath>

namespace sc76
{

void sub_46c290(App* app, CPU& cpu);
void sub_4447b0(App* app, CPU& cpu);
void sub_458140(App* app, CPU& cpu);

namespace native
{

namespace
{

// 0x46bc00: a point moved by a matrix, as the x87 code does it: x = ((p0 m0 + p1 m3) + p2 m6) + m9, y and z the same with the
// next column. NEON multiplies and adds in two steps, like the x87 unit.
struct Mover
{
    float32x4_t c0, c1, c2, t;
    explicit Mover(const float* m)
    {
        c0 = vld1q_f32(m);
        c1 = vld1q_f32(m + 3);
        c2 = vld1q_f32(m + 6);
        t = vcombine_f32(vld1_f32(m + 9), vld1_dup_f32(m + 11));
    }
    void move(const float* p, float* out) const
    {
        const float32x2_t xy = vld1_f32(p);
        float32x4_t r = vmulq_lane_f32(c0, xy, 0);
        r = vmlaq_lane_f32(r, c1, xy, 1);
        r = vmlaq_n_f32(r, c2, p[2]);
        r = vaddq_f32(r, t);
        vst1_f32(out, vget_low_f32(r));
        vst1q_lane_f32(out + 2, r, 2);
    }
    void move(const float* p, float* out, const float* q, float* out2) const     // two at once, which hides the delays of NEON
    {
        const float32x2_t a = vld1_f32(p), b = vld1_f32(q);
        float32x4_t r = vmulq_lane_f32(c0, a, 0), s = vmulq_lane_f32(c0, b, 0);
        r = vmlaq_lane_f32(r, c1, a, 1);
        s = vmlaq_lane_f32(s, c1, b, 1);
        r = vmlaq_n_f32(r, c2, p[2]);
        s = vmlaq_n_f32(s, c2, q[2]);
        r = vaddq_f32(r, t);
        s = vaddq_f32(s, t);
        vst1_f32(out, vget_low_f32(r));
        vst1q_lane_f32(out + 2, r, 2);
        vst1_f32(out2, vget_low_f32(s));
        vst1q_lane_f32(out2 + 2, s, 2);
    }
};

inline uint32_t bitsOf(float f)         { uint32_t u; memcpy(&u, &f, 4); return u; }
inline float floatOf(uint32_t u)        { float f; memcpy(&f, &u, 4); return f; }
const uint32_t Sign = 0x80000000;

// 0x45ca80: every colour of an object (+0x40 of them at +0x48) gets the alpha: 0xff for 1, else alpha * 255 cut to an integer, and
// bit 0 of +4 then tells that it lets the background through. Returns the alpha in the top byte.
reg32 setAlpha(CPU& cpu, reg32 object, float alpha)
{
    reg32* o = at<reg32>(object);
    reg32 flags = o[1] & ~1u, top = 0xff000000;
    cpu.fpu.compare(alpha, 1.0f);                   // equal, or not to be compared
    if (!(cpu.fpu.status.word & 0x4000))
    {
        top = reg32(x86::truncInteger64(alpha * 255.0f)) << 24;
        flags |= 1;
    }
    o[1] = flags;
    uint32_t* colour = at<uint32_t>(o[18]);
    for (reg32 n = o[16]; n; --n, ++colour)
        *colour = (*colour & 0xffffff) | top;
    return top;
}

// 0x45d8c0: the handlers an object has, bits of +0x64, +0x68 of them: handler k of the table at 0x4f0c9c (16 bytes each) gets 3,
// the next word of the list at +0x6c, the object and the value.
reg32 handle(App* app, CPU& cpu, reg32 object, reg32 value)
{
    reg32 count = word(object + 0x68);
    if (!count)
        return 0;
    for (reg32 bit = 0, done = 0; done < count; ++bit)
    {
        if (word(object + 0x64) & 1u << (bit & 31))
        {
            callAddress(app, cpu, word(0x4f0c9c + 16 * bit), { 3, word(word(object + 0x6c) + 4 * done), object, value });
            ++done;
        }
        count = word(object + 0x68);
    }
    return count;
}

}

// The points of a shape that collides, moved to where its object is (object, matrix). Shape 1 is a list of 0x24 bytes with a point at
// +4 and its place at +0x10. Shape 2 has two lists of points; its matrix is turned half round first when [4] is below zero
// (0x46c290). Then the point of the object itself, +0xc to +0x18. Other shapes are left alone.
void sub_4829a0(App* app, CPU& cpu)
{
    const reg32 object = arg(cpu, 1), matrix = arg(cpu, 2);
    const reg32 kind = word(object);
    if (kind == 1)
    {
        const Mover mover(at<float>(matrix));
        const reg32 items = word(object + 0x2c);
        int32_t i = int32_t(word(object + 4)) - 1;
        for (; i >= 1; i -= 2)
        {
            const reg32 a = items + reg32(i) * 0x24, b = a - 0x24;
            mover.move(at<float>(a + 4), at<float>(a + 0x10), at<float>(b + 4), at<float>(b + 0x10));
        }
        if (i == 0)
            mover.move(at<float>(items + 4), at<float>(items + 0x10));
    }
    else if (kind == 2)
    {
        const reg32 dst = word(object + 0x3c);
        reg32 src = word(object + 0x2c);
        const reg32 esp = cpu.esp;
        cpu.esp -= 0x38;                                // the copy of the matrix lies where the game has it, on its stack
        const reg32 copy = cpu.esp;
        memcpy(at<void>(copy), at<void>(matrix), 0x34);
        *at<uint8_t>(copy + 0x31) = 1;
        if (!(*at<float>(copy + 0x10) >= 0.0f))
            call(app, cpu, sub_46c290, { copy, 0x40490fdb, 1 });      // pi
        const Mover mover(at<float>(copy));
        cpu.esp = esp;
        const int32_t n = int32_t(word(object + 4));
        int32_t i = 0;
        for (; i + 1 < n; i += 2, src += 24)
            mover.move(at<float>(src), at<float>(dst + 12 * reg32(i)), at<float>(src + 12), at<float>(dst + 12 * reg32(i) + 12));
        if (i < n)
            mover.move(at<float>(src), at<float>(dst + 12 * reg32(i)));
    }
    else
        return ret(cpu, kind - 2);
    Mover(at<float>(matrix)).move(at<float>(object + 0xc), at<float>(object + 0x18));
    ret(cpu, matrix);
}

// The product of two matrices of three rows and a translation (a, b, result): the rows and the translation of a moved by b. Loads and
// stores in the order of the x87 code, so that the result is the same when it is a or b.
void sub_46bfb0(App*, CPU& cpu)
{
    const reg32 a = arg(cpu, 1), b = arg(cpu, 2), c = arg(cpu, 3);
    const float* const s = at<float>(a);
    const float* const m = at<float>(b);
    float* const d = at<float>(c);
    uint8_t* const flags = at<uint8_t>(c + 0x30);
    flags[0] = 0, flags[1] = 1, flags[2] = 0, flags[3] = 0xff;
    for (int r = 0; r < 9; r += 3)
    {
        d[r] = (m[3] * s[r + 1] + m[6] * s[r + 2]) + s[r] * m[0];
        d[r + 1] = (m[4] * s[r + 1] + s[r] * m[1]) + m[7] * s[r + 2];
        d[r + 2] = (m[5] * s[r + 1] + s[r] * m[2]) + m[8] * s[r + 2];
    }
    d[9] = ((m[3] * s[10] + m[6] * s[11]) + s[9] * m[0]) + m[9];
    d[10] = ((m[4] * s[10] + s[9] * m[1]) + m[7] * s[11]) + m[10];
    d[11] = ((m[5] * s[10] + s[9] * m[2]) + m[8] * s[11]) + m[11];
    flags[0] = 0, flags[1] = 1;
    ret(cpu, a + 36);
}

// Whether two boxes (high corner, low corner) overlap. A box with a NaN in it counts as overlapping on that axis where the x87 code
// lets it through: one of the two tests of an axis passes NaN, the other does not.
void sub_470b60(App*, CPU& cpu)
{
    const float* a = at<float>(arg(cpu, 1));
    const float* b = at<float>(arg(cpu, 2));
    for (int i = 0; i < 3; ++i)
        if (a[3 + i] > b[i] || !(a[i] >= b[3 + i]))
            return ret(cpu, 0);
    ret(cpu, 1);
}

// The sector of the track nearest to a point, by x and z (point): -1 without a track (0x40dc30 gives 0x4da328). Ties go to the later
// sector.
void sub_43b330(App*, CPU& cpu)
{
    const reg32 point = arg(cpu, 1);
    if (!word(0x4da328))
        return ret(cpu, ~0u);
    reg32 nearest = ~0u;
    float least = floatOf(0x7f7fc99e);
    const int32_t count = int32_t(word(0x4df9dc));
    const float* p = at<float>(point);
    const float* s = count > 0 ? at<float>(word(0x4df9e0)) : nullptr;
    for (int32_t i = 0; i < count; ++i, s += 8)
    {
        const float dx = s[1] - p[0], dz = s[3] - p[2];
        const float d = dz * dz + dx * dx;
        if (int32_t(bitsOf(d - least)) <= 0)
            least = d, nearest = reg32(i);
    }
    ret(cpu, nearest);
}

// The ground under a point (part of the track, counter). For each triangle of the part that is not out of view at all three corners
// (bytes at +0xc), faces up against the direction at 0x4dfb80, has the point (0x4dfb40) over it in x and z and not all corners
// above the point or below the floor at 0x4dfb6c: the height of its plane under the point. Each counts in *counter; the one
// nearest to the point is kept at 0x4dfb54 (its square distance) and at *0x4dfb3c. The globals are read again where the x87 code
// reads them, because the result may be written over them.
void sub_441710(App*, CPU& cpu)
{
    const reg32 part = arg(cpu, 1), counter = arg(cpu, 2);
    if (word(part + 0x14))
        return ret(cpu, 1);
    const reg32 mesh = word(part + 4);
    if (int32_t(word(mesh + 0x4c)) <= 0)
        return ret(cpu, 1);
    const uint8_t* const flags = at<uint8_t>(word(part + 0xc));
    const float* normal = at<float>(word(mesh + 0x54));
    const uint16_t* corner = at<uint16_t>(word(mesh + 0x50));
    const auto global = [](reg32 address) { return *at<float>(address); };
    const auto below = [](float a, float b, float c) { return (bitsOf(a) & bitsOf(b) & bitsOf(c)) >> 31; };
    for (int32_t i = 0;;)
    {
        const uint32_t ia = corner[0], ib = corner[1], ic = corner[2];
        if (!(flags[ia] & flags[ib] & flags[ic])
            && int32_t(bitsOf((global(0x4dfb88) * normal[2] + global(0x4dfb84) * normal[1]) + global(0x4dfb80) * normal[0])) <= 0)
        {
            const float* v = at<float>(word(mesh + 0x30));
            const float x0 = v[3 * ia], y0 = v[3 * ia + 1], z0 = v[3 * ia + 2];
            const float x1 = v[3 * ib], y1 = v[3 * ib + 1], z1 = v[3 * ib + 2];
            const float x2 = v[3 * ic], y2 = v[3 * ic + 1], z2 = v[3 * ic + 2];
            const float t0 = global(0x4dfb44) - y0, t1 = global(0x4dfb44) - y1, t2 = global(0x4dfb44) - y2;
            const float f0 = y0 - global(0x4dfb6c), f1 = y1 - global(0x4dfb6c), f2 = y2 - global(0x4dfb6c);
            if (!below(t2, t1, t0) && !below(f2, f1, f0))
            {
                const float e1z = z1 - z0, e1x = -(x1 - x0);
                const float c1 = (global(0x4dfb48) - z0) * e1x + (global(0x4dfb40) - x0) * e1z;
                const float e2z = z2 - z1, e2x = -(x2 - x1);
                const float c2 = (global(0x4dfb40) - x1) * e2z + (global(0x4dfb48) - z1) * e2x;
                const float e3z = z0 - z2, e3x = -(x0 - x2);
                const float c3 = (global(0x4dfb48) - z2) * e3x + (global(0x4dfb40) - x2) * e3z;
                if (bitsOf(c1) <= Sign && bitsOf(c2) <= Sign && bitsOf(c3) <= Sign)
                {
                    const uint32_t keptX = word(0x4dfb40), keptZ = word(0x4dfb48);
                    float h = (x0 * normal[0] + z0 * normal[2]) + y0 * normal[1];
                    h = h - global(0x4dfb40) * normal[0];
                    h = h - global(0x4dfb48) * normal[2];
                    h = h / normal[1];
                    if (!(h > global(0x4dfb44)))
                    {
                        ++*at<reg32>(counter);
                        const float dx = global(0x4dfb40) - floatOf(keptX), dy = global(0x4dfb44) - h, dz = global(0x4dfb48) - floatOf(keptZ);
                        const float d = (dz * dz + dy * dy) + dx * dx;
                        if (bitsOf(d - global(0x4dfb54)) > Sign)
                        {
                            *at<float>(0x4dfb54) = d;
                            reg32* out = at<reg32>(word(0x4dfb3c));
                            out[0] = keptX;
                            out[1] = bitsOf(h);
                            out[2] = keptZ;
                        }
                    }
                }
            }
        }
        corner += 3, normal += 3;
        if (!(++i < int32_t(word(mesh + 0x4c))))
            break;
    }
    ret(cpu, 1);
}

// The box of an object in the world grows by the eight corners of its own box (node, box). The corners (low corner at +0x24 of the
// node's shape, high corner at +0x30) are moved by the node's matrix at +0x24 as 0x46bba0 moves them, in the game's order, and each
// widens the box (high corner, low corner) where it lies outside. A NaN replaces the low corner, as the x87 tests let it.
void sub_45c220(App*, CPU& cpu)
{
    const reg32 node = arg(cpu, 1), box = arg(cpu, 2);
    const float* own = at<float>(word(node + 0xa8) + 0x24);
    const float lx = own[0], ly = own[1], lz = own[2], hx = own[3], hy = own[4], hz = own[5];
    const float corners[8][3] = { { hx, hy, hz }, { hx, ly, hz }, { hx, ly, lz }, { hx, hy, lz },
                                  { lx, ly, lz }, { lx, hy, lz }, { lx, hy, hz }, { lx, ly, hz } };
    float moved[8][4];
    const Mover mover(at<float>(node + 0x24));
    for (int i = 0; i < 8; i += 2)
        mover.move(corners[i], moved[i], corners[i + 1], moved[i + 1]);
    float* const p = at<float>(box);
    for (int i = 0; i < 8; ++i)
    {
        for (int k = 0; k < 3; ++k)
            if (!(moved[i][k] >= p[3 + k]))
                p[3 + k] = moved[i][k];
        for (int k = 0; k < 3; ++k)
            if (moved[i][k] > p[k])
                p[k] = moved[i][k];
    }
    ret(cpu, 1);
}

// 0x45ca80, see setAlpha. The x86 code keeps the number of colours and the alpha in the places of its arguments.
void sub_45ca80(App*, CPU& cpu)
{
    const reg32 object = arg(cpu, 1);
    const reg32 top = setAlpha(cpu, object, *at<float>(cpu.esp + 8));
    *at<reg32>(cpu.esp + 4) = word(object + 0x40);
    *at<reg32>(cpu.esp + 8) = top;
    ret(cpu, 1);
}

// 0x413210: the box around the four corners at node + 0x44, the lowest values at +0x2c and the highest at +0x20, compared as the
// x86 code does it: by the sign of the difference. Then +0x10 = b + 0x14 plus c, and +0x1c the larger of b + 8 and b + 0xc.
void sub_413210(App*, CPU& cpu)
{
    const reg32 node = arg(cpu, 1), b = arg(cpu, 2), c = arg(cpu, 3);
    reg32* n = at<reg32>(node);
    const reg32* p = at<reg32>(n[17]);
    reg32 *low = n + 11, *high = n + 8;
    low[0] = p[0], low[1] = p[1], low[2] = p[2];
    high[0] = p[0], high[1] = p[1], high[2] = p[2];
    for (int i = 1; i < 4; ++i)
        for (int k = 0; k < 3; ++k)
        {
            const reg32 q = p[3 * i + k];
            low[k] = int32_t(bitsOf(floatOf(low[k]) - floatOf(q))) < 0 ? low[k] : q;
            high[k] = int32_t(bitsOf(floatOf(high[k]) - floatOf(q))) < 0 ? q : high[k];
        }
    const float* f = at<float>(b);
    const float* add = at<float>(c);
    float* out = at<float>(node + 0x10);
    out[0] = f[5] + add[0];
    out[1] = f[6] + add[1];
    out[2] = f[7] + add[2];
    cpu.fpu.compare(f[2], f[3]);
    const bool below = cpu.fpu.status.word & 0x100;  // or not to be compared
    n[7] = word(b + (below ? 0xc : 8));
    ret(cpu, below ? n[7] : c);
}

// 0x413450: for items start to end (0x2c bytes each from +0x4c: angle, alpha, half width, half length, -, centre), a rectangle
// turned by the angle around the centre, which the matrix at [car + 0xac] + 0xbc moves. Its corners, moved by car + 0x24, become
// the vertices of the object of the item (+0x10), and the alpha goes into its colours (0x45ca80).
void sub_413450(App*, CPU& cpu)
{
    const reg32 base = arg(cpu, 1), start = arg(cpu, 2), end = arg(cpu, 3), car = arg(cpu, 4);
    if (int32_t(start) >= int32_t(end))
        return ret(cpu, start);
    const Mover centre(at<float>(word(car + 0xac) + 0xbc)), corner(at<float>(car + 0x24));
    for (reg32 i = start; i != end; ++i)
    {
        const float* item = at<float>(base + 0x4c + 0x2c * i);
        const reg32 object = word(base + 0x10 + 4 * i);
        setAlpha(cpu, object, item[1]);
        float v[3];
        centre.move(item + 5, v);
        const double c = ::cos(double(item[0])), s = ::sin(double(item[0]));
        const float a = float(c * item[2]), b = float(s * item[3]), d = float(s * item[2]), e = float(c * item[3]);
        const float p[4][3] = { { v[0] - a, b + v[1], v[2] }, { d + v[0], e + v[1], v[2] }, { v[0] - d, v[1] - e, v[2] },
                                { a + v[0], v[1] - b, v[2] } };
        float* out = at<float>(word(object + 0x44));
        corner.move(p[0], out, p[1], out + 3);
        corner.move(p[2], out + 6, p[3], out + 9);
    }
    ret(cpu, 0);
}

// 0x485af0: the points of each object of a list (arg 2 of them at arg 3) moved into the view of matrix m (arg 1), when it is another
// than the one the object saw last (+0xc: 12 values compared, 13 kept). Only points whose record (24 bytes at +4) has 0x40 at +0x14.
void sub_485af0(App*, CPU& cpu)
{
    const reg32 m = arg(cpu, 1);
    const int32_t count = int32_t(arg(cpu, 2));
    const float* f = at<float>(m);
    reg32 list = arg(cpu, 3);
    for (int32_t i = 0; i < count; ++i, list += 4)
    {
        const reg32 object = word(list);
        if (!memcmp(at<reg32>(object + 0xc), f, 48))
            continue;
        memcpy(at<reg32>(object + 0xc), f, 52);
        const reg32 header = word(object);
        const int32_t n = int32_t(word(header + 0x2c));
        const float* p = at<float>(word(header + 0x30));
        uint8_t* record = at<uint8_t>(word(object + 4));
        for (int32_t k = 0; k < n; ++k, p += 3, record += 0x18)
        {
            if (!(record[0x14] & 0x40))
                continue;
            const float dx = p[0] - f[9], dy = p[1] - f[10], dz = p[2] - f[11];
            float* out = reinterpret_cast<float*>(record);
            out[2] = (dz * f[8] + dy * f[7]) + dx * f[6];
            out[1] = (dz * f[5] + dy * f[4]) + dx * f[3];
            out[0] = (dz * f[2] + dy * f[1]) + dx * f[0];
        }
    }
    ret(cpu, 1);
}

// 0x485bd0: for the same points (0x485af0), on which sides of each box they lie (arg 1: +4 boxes of 24 bytes at +0x2c, the highest
// corner first): 6 bits per box from +0xc of the record, at +0x12 those of all boxes, at +0x13 the last box the point is in (0xff:
// none). By the sign of the differences, as the x86 code does it.
void sub_485bd0(App*, CPU& cpu)
{
    const reg32 boxes = arg(cpu, 1);
    const int32_t count = int32_t(arg(cpu, 2)), boxCount = int32_t(word(boxes + 4));
    const float* first = at<float>(word(boxes + 0x2c));
    reg32 list = arg(cpu, 3);
    const auto side = [](float a, float b, uint8_t bit) { return uint8_t(int32_t(bitsOf(a - b)) < 0 ? bit : 0); };
    for (int32_t i = 0; i < count; ++i, list += 4)
    {
        const reg32 object = word(list);
        const int32_t n = int32_t(word(word(object) + 0x2c));
        uint8_t* record = at<uint8_t>(word(object + 4));
        for (int32_t k = 0; k < n; ++k, record += 0x18)
        {
            if (!(record[0x14] & 0x40))
                continue;
            record[0x13] = 0xff;
            const float* p = reinterpret_cast<const float*>(record);
            const float* b = first;
            uint8_t all = 0xff;
            for (int32_t j = 0; j < boxCount; ++j, b += 6)
            {
                const uint8_t code = side(p[0], b[3], 1) | side(b[0], p[0], 2) | side(p[1], b[4], 4) | side(b[1], p[1], 8) |
                                     side(p[2], b[5], 0x10) | side(b[2], p[2], 0x20);
                record[0xc + j] = code;
                if (!code)
                    record[0x13] = uint8_t(j);
                all &= code;
            }
            record[0x12] = all;
        }
    }
    ret(cpu, 1);
}

// 0x444350: the marks a car leaves, a ring of 10 items of 0x34 bytes from +0xb0 (as in 0x413450, and +0x18 chooses the object, +0x1c
// the place), +4 of them from +8: rectangles turned by the angle, with other sides than 0x413450. First those from +8 to the end of
// the ring, then those from its beginning; then they are drawn in the same order (0x4447b0, 0x458140).
void sub_444350(App* app, CPU& cpu)
{
    if (!word(0x4dfc24))
        return ret(cpu, 0);
    const reg32 marks = arg(cpu, 1), car = arg(cpu, 2), n = word(marks + 4), start = word(marks + 8), sum = n + start;
    const reg32 over = reg32(int32_t(10 - n - start) >> 31), end = (~over & sum) + (over & 10);
    const reg32 rest = reg32(int32_t(end - n) >> 31), wrap = ((sum - end) & ~rest) + (start & rest);
    const Mover centre(at<float>(word(car + 0xac) + 0xbc)), corner(at<float>(car + 0x24));
    const float* place = at<float>(marks + 0x2b8);
    const auto object = [&](reg32 i, reg32 item) { return word(marks + 0x10 + 4 * (i + 10 * word(item + 0x18))); };
    const auto mark = [&](reg32 i) {
        const reg32 item = marks + 0xb0 + 0x34 * i, target = object(i, item);
        const float* f = at<float>(item);
        setAlpha(cpu, target, f[1]);
        float v[3] = { place[0] + f[7], f[8] + place[1], f[9] + place[2] };
        centre.move(v, v);
        const double c = ::cos(double(f[0]));
        const float s = float(::sin(double(f[0]))), h2 = f[2], h3 = f[3];
        const float a = float(c * h2), b = s * h2;
        const float p[4][3] = { { v[0] - a, (s + 1.0f) * h3 + v[1], v[2] }, { b + v[0], float(c + 1.0) * h3 + v[1], v[2] },
                                { v[0] - b, v[1] - (float(c * h3) - h3), v[2] }, { a + v[0], v[1] - (s * h3 - h3), v[2] } };
        float* out = at<float>(word(target + 0x44));
        corner.move(p[0], out, p[1], out + 3);
        corner.move(p[2], out + 6, p[3], out + 9);
    };
    const auto draw = [&](reg32 i) {
        const reg32 item = marks + 0xb0 + 0x34 * i;
        call(app, cpu, sc76::sub_4447b0, { object(i, item), item, item + 0x1c });
        call(app, cpu, sc76::sub_458140, { object(i, item), 0, 3 });
    };
    for (reg32 i = start; int32_t(i) < int32_t(end); ++i)
        mark(i);
    for (reg32 i = 0; int32_t(i) < int32_t(wrap); ++i)
        mark(i);
    const reg32 again = word(marks + 8);
    for (reg32 i = again; int32_t(i) < int32_t(end); ++i)
        draw(i);
    for (reg32 i = 0; int32_t(i) < int32_t(wrap); ++i)
        draw(i);
    // The x86 code keeps its counters in the places of its arguments.
    *at<reg32>(cpu.esp + 4) = int32_t(wrap) > 0 ? wrap : 0;
    if (int32_t(again) < int32_t(end))
        *at<reg32>(cpu.esp + 8) = marks + 0xcc + 0x34 * end;
    ret(cpu, wrap);
}

// 0x4366f0: of the two points of all sections of the track (0x4dd210 of them, 0xb0 bytes each from [0x4dd214], at +0x18 and +0x24)
// the nearest to p in x and z, and how far p lies to the side of the line from it to the same point of the next section (arg 2).
void sub_4366f0(App*, CPU& cpu)
{
    const float* p = at<float>(arg(cpu, 1));
    const int32_t n = int32_t(word(0x4dd210));
    const reg32 base = word(0x4dd214);
    float best = *at<float>(0x4ae8c4), d = 0.0f;
    int32_t nearest = 0;
    bool first = false;
    for (int32_t i = 0; i < n; ++i)
    {
        const float* s = at<float>(base + 0xb0 * i);
        float dx = p[0] - s[6], dz = p[2] - s[8];
        d = dz * dz + dx * dx;
        if (!(d >= best))
            best = d, nearest = i, first = true;
        dx = p[0] - s[9], dz = p[2] - s[11];
        d = dz * dz + dx * dx;
        if (!(d >= best))
            best = d, nearest = i, first = false;
    }
    if (n > 0)
        *at<float>(cpu.esp + 4) = d;                // the x86 code keeps it in the place of its first argument
    const int32_t next = nearest + 1 < n ? nearest + 1 : 0;
    const reg32 side = first ? 0x18 : 0x24;
    const float *a = at<float>(base + 0xb0 * nearest + side), *b = at<float>(base + 0xb0 * next + side);
    float v[3] = { -(b[2] - a[2]), 0.0f, b[0] - a[0] };
    normalise(v, v);
    *at<float>(arg(cpu, 2)) = v[2] * (p[2] - a[2]) + v[0] * (p[0] - a[0]);
    ret(cpu, 1);
}
// 0x46d5c0: the vector with the length 1, the length from the square root of the x87 unit.
void sub_46d5c0(App*, CPU& cpu)
{
    const float* v = at<float>(arg(cpu, 1));
    float* out = at<float>(arg(cpu, 2));
    const float x = v[0], y = v[1], z = v[2], scale = 1.0f / sqrtf((x * x + y * y) + z * z);
    out[0] = scale * v[0];
    out[1] = scale * v[1];
    out[2] = scale * v[2];
    ret(cpu, arg(cpu, 1));
}

// 0x486c80: the record (64 bytes, [0x4f25b4] of them at [0x4f25a8]) of a mesh, made when there is none: room for +0x2c vertices of
// 24 bytes from [0x4f25ac] and +0x4c bytes from [0x4f25b0], both cleared, and a matrix at +0xc that leaves all as it is (0x46bf30).
void sub_486c80(App*, CPU& cpu)
{
    const reg32 mesh = arg(cpu, 1), records = word(0x4f25a8), count = word(0x4f25b4);
    for (reg32 i = 0; int32_t(i) < int32_t(count); ++i)
        if (word(records + 0x40 * i) == mesh)
            return ret(cpu, records + 0x40 * i);
    const reg32 vertices = word(mesh + 0x2c), bytes = word(mesh + 0x4c), record = records + (count << 6);
    reg32* r = at<reg32>(record);
    r[0] = mesh;
    r[1] = word(0x4f25ac) + 24 * word(0x4f25b8);
    r[2] = word(0x4f25bc) + word(0x4f25b0);
    reg32* m = r + 3;
    uint8_t* flags = at<uint8_t>(record + 0xc + 0x30);
    m[1] = m[2] = m[3] = m[5] = m[6] = m[7] = m[9] = m[10] = m[11] = 0;
    m[0] = m[4] = m[8] = 0x3f800000;
    flags[0] = 3, flags[1] = 1, flags[2] = 0, flags[3] = 0xff;
    memset(at<uint8_t>(r[1]), 0, 24 * vertices);
    memset(at<uint8_t>(r[2]), 0, bytes);
    *at<reg32>(0x4f25b4) = count + 1;
    *at<reg32>(0x4f25b8) += vertices;
    *at<reg32>(0x4f25bc) += bytes;
    ret(cpu, record);
}

// 0x4570c0: the function of an object (+0x98) gets the object and three values.
static reg32 visit(App* app, CPU& cpu, reg32 object, reg32 a, reg32 b, reg32 c)
{
    cpu.eax = object, cpu.ecx = b, cpu.edx = a;
    return callAddress(app, cpu, word(object + 0x98), { object, a, b, c });
}

void sub_4570c0(App* app, CPU& cpu)
{
    ret(cpu, visit(app, cpu, arg(cpu, 1), arg(cpu, 2), arg(cpu, 3), arg(cpu, 4)));
}

// 0x456b70: 0x4570c0 for the objects of a tree (+4: the first; +0x9c the first child, +0xa0 the next, +0xa4 the parent), the children
// before their parent, until one gives back 0. The way through it is that of the x86 code.
void sub_456b70(App* app, CPU& cpu)
{
    const reg32 root = word(arg(cpu, 1) + 4), a = arg(cpu, 2), b = arg(cpu, 3), c = arg(cpu, 4);
    *at<reg32>(cpu.esp + 4) = root;                 // kept in the place of the first argument
    reg32 n = root;
    while (n)
    {
        while (word(n + 0x9c))
            n = word(n + 0x9c);
        if (!visit(app, cpu, n, a, b, c))
            return ret(cpu, 0);
        while (!word(n + 0xa0) && word(n + 0xa4))
        {
            n = word(n + 0xa4);
            if (!visit(app, cpu, n, a, b, c))
                return ret(cpu, 0);
            if (n == root)
                return ret(cpu, 1);
        }
        n = word(n + 0xa0);
    }
    ret(cpu, 1);
}

// The handlers of an object (object, value), see handle().
void sub_45d8c0(App* app, CPU& cpu)
{
    ret(cpu, handle(app, cpu, arg(cpu, 1), arg(cpu, 2)));
}

// Calls a function for every object of the list at 0x4f0e9c (0x4f0c8c of them, gaps are 0) with the object and two values, as long
// as it gives 2. For every picture the game calls it with 0x45d940, which only calls the handlers of the object and gives 2: that is
// done here without the detour through the guest.
void sub_45d2b0(App* app, CPU& cpu)
{
    const reg32 function = arg(cpu, 1), value1 = arg(cpu, 2), value2 = arg(cpu, 3);
    reg32 result = 2;
    for (reg32 i = 0; i < word(0x4f0c8c);)
    {
        const reg32 object = word(word(0x4f0e9c) + 4 * i);
        if (object)
        {
            if (function == 0x45d940)
                handle(app, cpu, object, value1), result = 2;
            else
                result = callAddress(app, cpu, function, { object, value1, value2 });
        }
        ++i;
        if (result != 2)
            break;
    }
    ret(cpu, result);
}

}

}
