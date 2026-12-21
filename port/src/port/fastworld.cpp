// Small functions of the game that run very often in a race, written natively (see fastdraw.cpp): what is in view (0x46eca0,
// 0x43b1f0), vectors and matrices, the pools the game takes its objects from (0x46b860).
#include "guestcode.h"
#include "neon.h"

namespace sc76
{

void sub_43b330(App* app, CPU& cpu);
void sub_486c80(App* app, CPU& cpu);

namespace native
{

namespace
{

struct Volume                           // what a mesh fills: a sphere and a box
{
    uint32_t    flags;
    float       centre[3], radius;
    float       high[3], low[3];
};
static_assert(sizeof(Volume) == 0x2c, "Volume");

struct Plane { float x, y, z, d; uint32_t sides; };     // sides: bytes 0 to 2, for which axes the low end is the nearer one

struct Frustum { Plane planes[6]; float high[3], low[3]; };
static_assert(offsetof(Frustum, high) == 0x78, "Frustum");

struct Planes                           // all six, by component; the last two twice
{
    float32x4x4_t   a, b;
    explicit Planes(const Frustum& f)
    {
        const float32x4_t zero = vdupq_n_f32(0.0f);
        a.val[0] = a.val[1] = a.val[2] = a.val[3] = zero;
        a = vld4q_lane_f32(&f.planes[0].x, a, 0);
        a = vld4q_lane_f32(&f.planes[1].x, a, 1);
        a = vld4q_lane_f32(&f.planes[2].x, a, 2);
        a = vld4q_lane_f32(&f.planes[3].x, a, 3);
        b = a;
        b = vld4q_lane_f32(&f.planes[4].x, b, 0);
        b = vld4q_lane_f32(&f.planes[5].x, b, 1);
        b = vld4q_lane_f32(&f.planes[4].x, b, 2);
        b = vld4q_lane_f32(&f.planes[5].x, b, 3);
    }
};

enum { Inside = 0, Partly = 1, Outside = 2 };
const uint32_t Sign = 0x80000000;

uint32_t sphereInView(const Frustum& f, const float* centre, float radius)
{
    const float32x4_t r = vdupq_n_f32(radius);
    const float32x4_t c = vld1q_f32(centre);                    // (the fourth is the radius, masked below)
    const uint32x4_t axes = vcombine_u32(vdup_n_u32(Sign), vcreate_u32(Sign));
    const uint32x4_t beyond = vorrq_u32(vreinterpretq_u32_f32(vsubq_f32(vaddq_f32(c, r), vld1q_f32(f.low))),
                                        vreinterpretq_u32_f32(vaddq_f32(vsubq_f32(vld1q_f32(f.high), c), r)));
    if (any(vandq_u32(beyond, axes)))
        return Outside;
    const Planes p(f);
    const auto distance = [&](const float32x4x4_t& n) {
        return vsubq_f32(vmlaq_lane_f32(vmlaq_lane_f32(vmulq_lane_f32(n.val[2], vget_high_f32(c), 0), n.val[0], vget_low_f32(c), 0),
                                        n.val[1], vget_low_f32(c), 1), n.val[3]);
    };
    const float32x4_t da = distance(p.a), db = distance(p.b);
    if (any(vandq_u32(vorrq_u32(vreinterpretq_u32_f32(vsubq_f32(r, da)), vreinterpretq_u32_f32(vsubq_f32(r, db))), vdupq_n_u32(Sign))))
        return Outside;
    const uint32x4_t inside = vandq_u32(vreinterpretq_u32_f32(vaddq_f32(da, r)), vreinterpretq_u32_f32(vaddq_f32(db, r)));
    return any(vbicq_u32(vdupq_n_u32(Sign), inside)) ? Partly : Inside;
}

uint32_t boxInView(const Frustum& f, const float* high, const float* low)
{
    const uint32x4_t axes = vcombine_u32(vdup_n_u32(Sign), vcreate_u32(Sign));
    const float32x4_t h = { high[0], high[1], high[2], 0.0f }, l = { low[0], low[1], low[2], 0.0f };
    const uint32x4_t beyond = vorrq_u32(vreinterpretq_u32_f32(vsubq_f32(h, vld1q_f32(f.low))), vreinterpretq_u32_f32(vsubq_f32(vld1q_f32(f.high), l)));
    if (any(vandq_u32(beyond, axes)))
        return Outside;
    const Planes p(f);
    uint32_t in = Sign;
    for (int half = 0; half < 2; ++half)
    {
        const float32x4x4_t& n = half ? p.b : p.a;
        const uint32x4_t sides = half ? uint32x4_t{ f.planes[4].sides, f.planes[5].sides, f.planes[4].sides, f.planes[5].sides }
                                      : uint32x4_t{ f.planes[0].sides, f.planes[1].sides, f.planes[2].sides, f.planes[3].sides };
        const uint32x4_t x = vtstq_u32(sides, vdupq_n_u32(0xff)), y = vtstq_u32(sides, vdupq_n_u32(0xff00)), z = vtstq_u32(sides, vdupq_n_u32(0xff0000));
        const float32x4_t hx = vdupq_n_f32(high[0]), hy = vdupq_n_f32(high[1]), hz = vdupq_n_f32(high[2]);
        const float32x4_t lx = vdupq_n_f32(low[0]), ly = vdupq_n_f32(low[1]), lz = vdupq_n_f32(low[2]);
        const float32x4_t nearest = vmlaq_f32(vmlaq_f32(vmulq_f32(vbslq_f32(x, lx, hx), n.val[0]), vbslq_f32(y, ly, hy), n.val[1]), vbslq_f32(z, lz, hz), n.val[2]);
        if (any(vandq_u32(vreinterpretq_u32_f32(vsubq_f32(n.val[3], nearest)), vdupq_n_u32(Sign))))
            return Outside;
        const float32x4_t farthest = vmlaq_f32(vmlaq_f32(vmulq_f32(vbslq_f32(x, hx, lx), n.val[0]), vbslq_f32(y, hy, ly), n.val[1]), vbslq_f32(z, hz, lz), n.val[2]);
        if (any(vbicq_u32(vdupq_n_u32(Sign), vreinterpretq_u32_f32(vsubq_f32(farthest, n.val[3])))))
            in = 0;
    }
    return in ? Inside : Partly;
}

inline void transform(const float* p, const float* m, float* out)       // 0x46bc00
{
    const float x = p[0], y = p[1], z = p[2];
    out[0] = x * m[0] + m[3] * y + m[6] * z + m[9];
    out[1] = m[1] * x + m[4] * y + m[7] * z + m[10];
    out[2] = m[2] * x + m[5] * y + m[8] * z + m[11];
}

}

// What of a volume is in view (frustum, volume, matrix or 0, where to put the volume in the world or 0): 0 all, 1 a part, 2 nothing.
void sub_46eca0(App*, CPU& cpu)
{
    const Frustum& f = *at<Frustum>(arg(cpu, 1));
    const Volume& v = *at<Volume>(arg(cpu, 2));
    const reg32 matrix = arg(cpu, 3), result = arg(cpu, 4);
    Volume local;
    Volume& w = result ? *at<Volume>(result) : local;
    if (!matrix)
    {
        if (result)
            w = v;
        return ret(cpu, boxInView(f, v.high, v.low));
    }
    const float* m = at<float>(matrix);
    if (!(*at<uint8_t>(matrix + 0x30) & 1))             // turned: only the sphere can be used
    {
        float centre[4];
        transform(v.centre, m, centre);
        float longest = m[0] * m[0] + m[1] * m[1] + m[2] * m[2];        // 0x46be00
        const float b = m[3] * m[3] + m[4] * m[4] + m[5] * m[5], c = m[6] * m[6] + m[7] * m[7] + m[8] * m[8];
        if (b > longest) longest = b;
        if (c > longest) longest = c;
        const float radius = root(longest) * v.radius;
        centre[3] = radius;
        w.flags = v.flags & ~4u;
        memcpy(w.centre, centre, sizeof(centre));
        return ret(cpu, sphereInView(f, centre, radius));
    }
    w.flags = v.flags;
    w.radius = v.radius;
    for (int i = 0; i < 3; ++i)
    {
        w.centre[i] = m[9 + i] + v.centre[i];
        w.low[i] = m[9 + i] + v.low[i];
        w.high[i] = m[9 + i] + v.high[i];
    }
    ret(cpu, boxInView(f, w.high, w.low));
}

// Calls a function for everything in view near the camera (?, camera, function, two arguments): the things of five sectors of the
// track, each once.
void sub_43b1f0(App* app, CPU& cpu)
{
    const reg32 camera = arg(cpu, 2), function = arg(cpu, 3), argument1 = arg(cpu, 4), argument2 = arg(cpu, 5);
    const int count = int(word(0x4df9dc));
    int sector = int(call(app, cpu, sub_43b330, { camera + 0x48 })) - 2;
    reg32* const list = at<reg32>(0x4df554);
    uint32_t total = 0;
    static reg32 s_seen[2048];
    const uint32_t mask = sizeof(s_seen) / sizeof(s_seen[0]) - 1;
    memset(s_seen, 0, sizeof(s_seen));
    for (int i = 0; i < 5; ++i, ++sector)
    {
        int s = sector < 0 ? count + sector : sector;
        if (s >= count)
            s -= count;
        const reg32* entry = at<reg32>(word(0x4df9e0) + reg32(s) * 32);
        const reg32* items = at<reg32>(entry[5]);
        for (int k = 0; k < int(entry[4]); ++k)
        {
            const reg32 item = items[k];
            uint32_t place = (item >> 4 ^ item >> 13) & mask;
            while (s_seen[place] && s_seen[place] != item)
                place = (place + 1) & mask;
            if (s_seen[place])
                continue;
            s_seen[place] = item;
            list[total++] = item;
        }
    }
    const Frustum& f = *at<Frustum>(word(camera + 0xac) + 0x2c);
    for (uint32_t i = 0; i < total; ++i)
    {
        const reg32 item = list[i];
        const float* box = at<float>(item + 0xc);
        if (boxInView(f, box, box + 3) == Outside)
            continue;
        ++*at<reg32>(0x4dfa20);
        if (callAddress(app, cpu, function, { item, argument1, argument2 }) == 1)
            return ret(cpu, 0);
    }
    ret(cpu, 1);
}

// Gives an object back to its pool (pool, object): looks for it in the pool's blocks. Where an object was found is kept, because the
// game gives the same objects back again and again and the search was the slow part. A kept place counts only while its block is
// still one of the pool's and still has the object at that place. An object is in one block only, so the result is the same.
void sub_46b860(App*, CPU& cpu)
{
    const reg32 pool = arg(cpu, 1), object = arg(cpu, 2), head = pool + 0x1c;
    const uint32_t count = word(pool + 0x10);
    struct Place { reg32 object, pool, block, index; };
    static Place s_places[1024];
    Place& kept = s_places[(object >> 3 ^ object >> 13) & 1023];
    reg32 found = 0, i = 0;
    if (kept.object == object && kept.pool == pool && kept.index < count && word(word(kept.block + 0xc) + 4 * kept.index) == object)
        for (reg32 block = word(head); block != head; block = word(block))
            if (block == kept.block)
            {
                found = block, i = kept.index;
                break;
            }
    const uint32x4_t wanted = vdupq_n_u32(object);
    for (reg32 block = found ? head : word(head); block != head; block = word(block))
    {
        const reg32* items = at<reg32>(word(block + 0xc));
        i = 0;
        for (; i + 8 <= count; i += 8)
        {
            __builtin_prefetch(items + i + 32);
            if (any(vorrq_u32(vceqq_u32(vld1q_u32(items + i), wanted), vceqq_u32(vld1q_u32(items + i + 4), wanted))))
                break;
        }
        while (i < count && items[i] != object)
            ++i;
        if (i == count)
            continue;
        found = block;
        kept = Place{ object, pool, block, i };
        break;
    }
    if (!found)
        return ret(cpu, 0);
    uint8_t* used = at<uint8_t>(word(found + 8)) + (i >> 3);
    *used = uint8_t(*used & ~(1u << (i & 7)));
    --*at<reg32>(found + 0x10);
    --*at<reg32>(pool + 0x14);
    ret(cpu, 1);
}

// The vector with the length 1 (in, out).
void sub_46d4d0(App*, CPU& cpu)
{
    normalise(at<float>(arg(cpu, 1)), at<float>(arg(cpu, 2)));
    ret(cpu);
}

// A free place in a block of a pool (block, where to put its number, pool): 0 when the block is full.
void sub_46b9d0(App*, CPU& cpu)
{
    const reg32 block = arg(cpu, 1), pool = arg(cpu, 3);
    reg32* const place = at<reg32>(arg(cpu, 2));
    if (word(pool + 0x10) <= word(block + 0x10))
        return ret(cpu, 0);
    const uint8_t* used = at<uint8_t>(word(block + 8));
    const int bytes = int(word(pool + 0x18));
    int i = 0;
    while (i < bytes && used[i] == 0xff)
        ++i;
    int bit = 0;
    while (bit < 8 && used[i] & 1 << bit)
        ++bit;
    *place = reg32(i * 8 + bit);
    ret(cpu, 1);
}

// The box around the four corners of a quad, its place and size (quad, wheel, offset).
void sub_4447b0(App*, CPU& cpu)
{
    const reg32 quad = arg(cpu, 1), wheel = arg(cpu, 2);
    const float *p = at<float>(word(quad + 0x44)), *offset = at<float>(arg(cpu, 3)), *w = at<float>(wheel);
    float *high = at<float>(quad + 0x20), *low = at<float>(quad + 0x2c), *place = at<float>(quad + 0x10);
    float32x4_t lowest = vld1q_f32(p), highest = lowest;
    for (int i = 0; i < 3; ++i)                             // (the last one has a word of something else behind it)
    {
        p += 3;
        const float32x4_t v = vld1q_f32(p);
        lowest = vminq_f32(lowest, v);
        highest = vmaxq_f32(highest, v);
    }
    vst1_f32(high, vget_low_f32(highest));
    vst1q_lane_f32(high + 2, highest, 2);
    vst1_f32(low, vget_low_f32(lowest));
    vst1q_lane_f32(low + 2, lowest, 2);
    place[0] = w[7] + offset[0];
    place[1] = w[8] + offset[1];
    place[2] = w[9] + offset[2];
    place[3] = w[2] < w[3] ? w[3] : w[2];
    ret(cpu);
}

// The triangles of a mesh that touch the box at [0x4f259c] (mesh): marks them and their corners, and puts the mesh on a list.
void sub_486a60(App* app, CPU& cpu)
{
    const reg32 mesh = arg(cpu, 1), entry = call(app, cpu, sub_486c80, { mesh });
    if (!entry)
        return ret(cpu);
    struct Corner { uint32_t other[5]; uint8_t code, rest[3]; };
    static_assert(sizeof(Corner) == 24, "Corner");
    Corner* const corners = at<Corner>(word(entry + 4));
    uint8_t* const touched = at<uint8_t>(word(entry + 8));
    const float *box = at<float>(word(0x4f259c)), *p = at<float>(word(mesh + 0x30));
    const int vertices = int(word(mesh + 0x2c)), triangles = int(word(mesh + 0x4c));
    const float32x4_t x0 = vdupq_n_f32(box[0]), y0 = vdupq_n_f32(box[1]), z0 = vdupq_n_f32(box[2]);
    const float32x4_t x1 = vdupq_n_f32(box[3]), y1 = vdupq_n_f32(box[4]), z1 = vdupq_n_f32(box[5]);
    const auto signs = [](float32x4_t a, float32x4_t b) { return vreinterpretq_u32_f32(vsubq_f32(a, b)); };
    for (int i = 0; i < vertices; i += 4, p += 12)          // (may read a little beyond the last one)
    {
        const float32x4x3_t v = vld3q_f32(p);
        uint32x4_t c = signs(v.val[0], x1);
        c = vsriq_n_u32(signs(x0, v.val[0]), c, 1);
        c = vsriq_n_u32(signs(v.val[2], z1), c, 1);
        c = vsriq_n_u32(signs(z0, v.val[2]), c, 1);
        c = vsriq_n_u32(signs(v.val[1], y1), c, 1);
        c = vsriq_n_u32(signs(y0, v.val[1]), c, 1);
        uint32_t code[4];
        lanes(vshrq_n_u32(c, 26), code);
        for (int k = 0; k < 4 && i + k < vertices; ++k)
            corners[i + k].code = uint8_t(code[k]);
    }
    const uint16_t* const index = at<uint16_t>(word(mesh + 0x50));
    uint32_t found = 0;
    for (int t = 0; t < triangles; ++t)
    {
        const uint16_t* c = index + 3 * t;
        touched[t] = !(corners[c[0]].code & corners[c[1]].code & corners[c[2]].code);
        found += touched[t];
    }
    if (!found)
        return ret(cpu);
    *at<reg32>(0x4f256c) += found;
    for (int t = 0; t < triangles; ++t)
        if (touched[t])
            corners[index[3 * t]].code = corners[index[3 * t + 1]].code = corners[index[3 * t + 2]].code = 0x40;
    reg32* const number = at<reg32>(word(0x4f2568));
    if (int32_t(*number) < int32_t(word(0x4f2594)))
        at<reg32>(word(0x4f2560))[(*number)++] = entry;
    ret(cpu);
}

}

}
