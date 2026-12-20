// The functions of the game that light vertices, written natively (see fastdraw.cpp): light zones of the track (0x460960),
// directional lights (0x469720), the colours of a draw (0x46a4f0) and the reflections on the cars (0x494f70).
#include "did3d.h"
#include "guestcode.h"
#include "neon.h"

#include <platform/log.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace sc76
{

void sub_460c90(App* app, CPU& cpu);

namespace native
{

namespace
{

inline uint32_t bits(float f)           { uint32_t u; memcpy(&u, &f, 4); return u; }
inline float number(uint32_t u)         { float f; memcpy(&f, &u, 4); return f; }

// ---- Light zones ----------------------------------------------------------------------------------------------------

// Each entry of a set of lights is a function and its data; this one darkens or brightens what lies in a polygon on the ground.
const reg32 LightZone = 0x498c90;

struct Zone
{
    const float*    centre;             // x at 0, z at 2, radius at 3
    const float*    edges;              // a point of each edge, three floats
    const float*    normals;            // of each edge
    const float*    limits;             // for each edge the distance from which on a point is fully inside
    float           inside, outside;
    int             count;
    explicit Zone(reg32 address)
    {
        const reg32* z = at<reg32>(address);
        const reg32* shape = at<reg32>(word(word(z[9] + 4) + 0xb4));
        centre = at<float>(address + 0x34);
        count = int(shape[4]);
        edges = at<float>(shape[5]);
        normals = at<float>(z[10]);
        limits = at<float>(z[11]);
        inside = *at<float>(address + 0x5c);
        outside = *at<float>(address + 0x60);
    }
    bool touches(const float* sphere) const
    {
        const float square = sphere[4] * sphere[4];
        for (int i = 0; i < count; ++i)
        {
            const float d = (sphere[1] - edges[3 * i]) * normals[3 * i] + (sphere[3] - edges[3 * i + 2]) * normals[3 * i + 2];
            if (int32_t(bits(d)) <= 0 && bits(square + d) > 0x80000000)
                return false;
        }
        return true;
    }
};

// The colour (grey, half of it in each byte) of every vertex: by its distance to the nearest edge, inside of the polygon.
void lightZone(const Zone& zone, const float* positions, uint32_t stride, const float* m, uint32_t count, uint32_t* out)
{
    const float32x4_t one = vdupq_n_f32(1.0f), two = vdupq_n_f32(2.0f), zero = vdupq_n_f32(0.0f);
    const uint8_t* in = reinterpret_cast<const uint8_t*>(positions);
    for (uint32_t i = 0; i < count; i += 4, in += 4 * stride)
    {
        const uint32_t n = std::min<uint32_t>(4, count - i);
        float32x4x3_t p = { { zero, zero, zero } };
        const auto position = [&](uint32_t k) { return reinterpret_cast<const float*>(in + (k < n ? k : 0) * stride); };
        p = vld3q_lane_f32(position(0), p, 0);
        p = vld3q_lane_f32(position(1), p, 1);
        p = vld3q_lane_f32(position(2), p, 2);
        p = vld3q_lane_f32(position(3), p, 3);
        float32x4_t x = p.val[0], z = p.val[2];
        if (m)
        {
            x = vaddq_f32(vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(p.val[0], m[0]), p.val[1], m[3]), p.val[2], m[6]), vdupq_n_f32(m[9]));
            z = vaddq_f32(vmlaq_n_f32(vmlaq_n_f32(vmulq_n_f32(p.val[0], m[2]), p.val[1], m[5]), p.val[2], m[8]), vdupq_n_f32(m[11]));
        }
        float32x4_t nearest = vdupq_n_f32(3.4e+38f), limit = one;
        for (int e = 0; e < zone.count; ++e)
        {
            const float *edge = zone.edges + 3 * e, *normal = zone.normals + 3 * e;
            const float32x4_t d = vmlaq_n_f32(vmulq_n_f32(vsubq_f32(x, vdupq_n_f32(edge[0])), normal[0]), vsubq_f32(z, vdupq_n_f32(edge[2])), normal[2]);
            const uint32x4_t nearer = less(d, nearest);
            nearest = vbslq_f32(nearer, d, nearest);
            limit = vbslq_f32(nearer, vdupq_n_f32(zone.limits[e]), limit);
        }
        // outside: 1; fully inside: the zone's light; between them in proportion
        const float32x4_t share = divide(vmulq_n_f32(nearest, zone.outside - zone.inside), limit);
        float32x4_t light = vbslq_f32(less(limit, nearest), vdupq_n_f32(zone.inside), vsubq_f32(vdupq_n_f32(zone.outside), share));
        light = vbslq_f32(less(nearest, zero), one, light);
        light = vbslq_f32(less(two, light), two, light);
        const uint32x4_t v = vreinterpretq_u32_s32(vcvtq_s32_f32(vmulq_n_f32(light, 127.0f)));
        uint32x4_t colour = vorrq_u32(v, vdupq_n_u32(0x7f00));
        colour = vorrq_u32(vshlq_n_u32(colour, 8), v);
        colour = vorrq_u32(vshlq_n_u32(colour, 8), v);
        if (n == 4)
            vst1q_u32(out + i, colour);
        else
        {
            uint32_t rest[4];
            vst1q_u32(rest, colour);
            memcpy(out + i, rest, n * 4);
        }
    }
}

// a = (a + 1) * b / 128
void multiply(uint32_t* a, const uint32_t* b, uint32_t count)
{
    const uint16x8_t one = vdupq_n_u16(1);
    uint32_t i = 0;
    for (; i + 2 <= count; i += 2)
    {
        const uint16x8_t v = vmulq_u16(vaddw_u8(one, vreinterpret_u8_u32(vld1_u32(a + i))), vmovl_u8(vreinterpret_u8_u32(vld1_u32(b + i))));
        vst1_u32(a + i, vreinterpret_u32_u8(vqshrn_n_u16(v, 7)));
    }
    if (i < count)
    {
        const uint16x8_t v = vmulq_u16(vaddw_u8(one, vreinterpret_u8_u32(vdup_n_u32(a[i]))), vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(b[i]))));
        a[i] = vget_lane_u32(vreinterpret_u32_u8(vqshrn_n_u16(v, 7)), 0);
    }
}

// The circles around the zones of a set, read once for each picture: nearly all zones are far from a mesh, and there are many meshes.
struct Circles
{
    enum { Most = 256 };
    reg32       set = 0, entries = 0, count = 0;
    uint32_t    scene = 0;
    float       x[Most + 16], z[Most + 16], r[Most + 16];

    bool read(reg32 address, reg32 list, reg32 n)
    {
        if (n > Most)
            return false;
        if (set == address && entries == list && count == n && scene == did3d::sceneNumber())
            return true;
        const reg32* entry = at<reg32>(list);
        for (reg32 i = 0; i < n; ++i, entry += 3)
        {
            x[i] = z[i] = 0, r[i] = INFINITY;                       // other functions are always called
            if (entry[0] == LightZone)
            {
                const float* zone = at<float>(entry[1] + 0x34);
                x[i] = zone[0], z[i] = zone[2], r[i] = zone[3];
            }
        }
        for (reg32 i = n; i < n + 16; ++i)                          // the rest of the last vectors: far away
            x[i] = z[i] = 1e15f, r[i] = 0;
        set = address, entries = list, count = n, scene = did3d::sceneNumber();
        return true;
    }
} s_circles;

}

// Light of the zones on a mesh (set of lights, mesh, where to put the address of the colours): 1 when there is any.
void sub_460960(App* app, CPU& cpu)
{
    const reg32 set = arg(cpu, 1), mesh = arg(cpu, 2), result = arg(cpu, 3);
    *at<reg32>(result) = 0;
    const reg32 count = word(set + 0xb8), list = word(set + 0xbc);
    if (!count)
        return ret(cpu, 0);
    const reg32* m = at<reg32>(mesh);
    const uint32_t vertices = m[7];
    const reg32 colours = call(app, cpu, sub_460c90, { vertices * 2 });
    const float* sphere = at<float>(m[3]);
    const bool known = s_circles.read(set, list, count);
    const float32x4_t sx = vdupq_n_f32(sphere[1]), sz = vdupq_n_f32(sphere[3]), sr = vdupq_n_f32(sphere[4]);
    uint8_t near[Circles::Most + 16];                           // 0: the zone cannot touch the mesh
    if (known)
        for (reg32 i = 0; i < count; i += 16)
        {
            const auto far = [&](reg32 k) {
                const float32x4_t dx = vsubq_f32(vld1q_f32(s_circles.x + k), sx), dz = vsubq_f32(vld1q_f32(s_circles.z + k), sz);
                const float32x4_t r = vaddq_f32(vld1q_f32(s_circles.r + k), sr);
                return vmovn_u32(vcgtq_s32(vreinterpretq_s32_f32(vmlsq_f32(vmlaq_f32(vmulq_f32(dz, dz), dx, dx), r, r)), vdupq_n_s32(0)));
            };
            const uint16x4_t a = far(i), b = far(i + 4), c = far(i + 8), d = far(i + 12);
            vst1q_u8(near + i, vmvnq_u8(vcombine_u8(vmovn_u16(vcombine_u16(a, b)), vmovn_u16(vcombine_u16(c, d)))));
        }
    else
        memset(near, 0xff, sizeof(near));
    uint32_t hits = 0;
    for (reg32 i = 0; i < count; i += 4)
    {
        uint32_t word4 = 0xffffffff;
        if (known)
            memcpy(&word4, near + i, 4);
        if (!word4)
            continue;
        for (reg32 k = i; k < count && k < i + 4; ++k)
        {
            if (!(word4 >> (8 * (k - i)) & 1))
                continue;
            const reg32* entry = at<reg32>(list + 12 * k);
            const reg32 target = colours + (hits ? 4 * vertices : 0);
            if (entry[0] == LightZone)
            {
                const Zone zone(entry[1]);
                const float dx = zone.centre[0] - sphere[1], dz = zone.centre[2] - sphere[3], r = zone.centre[3] + sphere[4];
                if (int32_t(bits(dz * dz + dx * dx - r * r)) > 0 || !zone.touches(sphere))
                    continue;
                lightZone(zone, at<float>(m[8]), m[9], m[1] ? at<float>(m[1]) : nullptr, vertices, at<uint32_t>(target));
            }
            else if (callAddress(app, cpu, entry[0], { set, mesh, target, entry[1], entry[2] }) != 1)
                continue;
            if (hits++)
                multiply(at<uint32_t>(colours), at<uint32_t>(target), vertices);
        }
    }
    *at<reg32>(result) = hits ? colours : 0;
    ret(cpu, hits ? 1 : 0);
}

// ---- Directional light ----------------------------------------------------------------------------------------------

// Adds the light to the colours (mesh, light, colours): the normal of each vertex times the direction, both in bytes.
void sub_469720(App*, CPU& cpu)
{
    const reg32 *mesh = at<reg32>(arg(cpu, 1)), *light = at<reg32>(arg(cpu, 2)), *out = at<reg32>(arg(cpu, 3));
    const int count = int(mesh[0]);
    if (count <= 0)
        return ret(cpu, 1);
    const auto byte = [](float f) { return *at<uint8_t>(reg32(0x4f0fd4) - reg32(int32_t((f - 0.00781f) * -128.0f))); };     // 0x45faf0
    const float* direction = at<float>(arg(cpu, 2) + 0xc);
    const uint32_t packed = byte(direction[0]) | byte(direction[1]) << 8 | byte(direction[2]) << 16;
    const int8x8_t d = vreinterpret_s8_u32(vdup_n_u32(packed));
    // 0x469960: the light's colour times the strength, then times the mesh's colour
    const uint16x4_t strength = vld1_u16(at<uint16_t>(arg(cpu, 2) + 0x30));
    uint16x4_t c = vget_low_u16(vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(light[11]))));
    c = vadd_u16(vshr_n_u16(vmul_u16(c, strength), 6), vdup_n_u16(1));
    c = vshr_n_u16(vmul_u16(c, vget_low_u16(vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(mesh[7]))))), 7);
    const uint16x8_t colour = vcombine_u16(c, c);
    const uint8x8_t spread0 = vcreate_u8(0x0302010001000100ull), spread1 = vcreate_u8(0x0706050405040504ull);
    const uint8_t* normal = at<uint8_t>(mesh[5]);
    const uint8_t* shade = light[14] ? at<uint8_t>(light[14]) : nullptr;
    uint8_t* target = at<uint8_t>(out[1]);
    const uint32_t normalStride = mesh[6], shadeStride = light[15], stride = out[2];
    for (int i = 0; i < count; i += 2)
    {
        const bool both = i + 1 < count;
        uint32x2_t n = vdup_n_u32(0), t = n, s = n;
        n = vld1_lane_u32(reinterpret_cast<const uint32_t*>(normal), n, 0);
        t = vld1_lane_u32(reinterpret_cast<const uint32_t*>(target), t, 0);
        if (both)
        {
            n = vld1_lane_u32(reinterpret_cast<const uint32_t*>(normal + normalStride), n, 1);
            t = vld1_lane_u32(reinterpret_cast<const uint32_t*>(target + stride), t, 1);
        }
        const int32x4_t sums = vpaddlq_s16(vmull_s8(d, vreinterpret_s8_u32(n)));            // x + y and z of each
        const int16x4_t second = vreinterpret_s16_s32(vuzp_s32(vget_low_s32(sums), vget_high_s32(sums)).val[1]);
        const int16x4_t angle = vmax_s16(vqadd_s16(vqmovn_s32(sums), second), vdup_n_s16(0));
        const uint8x8_t a = vreinterpret_u8_s16(angle);
        uint16x8_t v = vreinterpretq_u16_u8(vcombine_u8(vtbl1_u8(a, spread0), vtbl1_u8(a, spread1)));
        v = vmulq_u16(vshrq_n_u16(v, 7), colour);
        if (shade)
        {
            s = vld1_lane_u32(reinterpret_cast<const uint32_t*>(shade), s, 0);
            if (both)
                s = vld1_lane_u32(reinterpret_cast<const uint32_t*>(shade + shadeStride), s, 1);
            v = vreinterpretq_u16_s16(vshrq_n_s16(vreinterpretq_s16_u16(v), 7));
            v = vmulq_u16(v, vaddw_u8(vdupq_n_u16(1), vreinterpret_u8_u32(s)));
            shade += 2 * shadeStride;
        }
        t = vreinterpret_u32_u8(vqadd_u8(vreinterpret_u8_u32(t), vqmovun_s16(vreinterpretq_s16_u16(vshrq_n_u16(v, 7)))));
        vst1_lane_u32(reinterpret_cast<uint32_t*>(target), t, 0);
        if (both)
            vst1_lane_u32(reinterpret_cast<uint32_t*>(target + stride), t, 1);
        normal += 2 * normalStride;
        target += 2 * stride;
    }
    ret(cpu, 1);
}

// ---- Colours of a draw ----------------------------------------------------------------------------------------------

// Colours with 128 as full light into a draw (diffuse, specular; the stride is 8 or more), double: the part above goes into the specular
// colour, whose alpha is the fog and stays. With an alpha for the diffuse colours, too.
void splitColours(uint32_t count, const uint32_t* in, uint8_t* out, uint32_t stride, bool twice, const uint32_t* alpha)
{
    const uint8x8_t keep = vcreate_u8(alpha ? 0xff000000ff000000ull : 0xff00000000000000ull), given = vcreate_u8(alpha ? *alpha << 24 : 0);
    const uint8x8_t fog = vcreate_u8(0xff00000000000000ull);
    const auto store = [&](uint32x2_t v) {
        uint32_t* p = reinterpret_cast<uint32_t*>(out);
        const uint8x8_t old = vorr_u8(vand_u8(vreinterpret_u8_u32(vld1_u32(p)), fog), given);
        vst1_u32(p, vreinterpret_u32_u8(vbsl_u8(keep, old, vreinterpret_u8_u32(v))));
        out += stride;
    };
    for (; count >= 4; count -= 4, in += 4)
    {
        const uint8x16_t c = vreinterpretq_u8_u32(vld1q_u32(in));
        const uint8x16_t diffuse = twice ? vqaddq_u8(c, c) : c, specular = twice ? vshlq_n_u8(vqsubq_u8(c, vdupq_n_u8(128)), 1) : vdupq_n_u8(0);
        const uint32x4x2_t pairs = vzipq_u32(vreinterpretq_u32_u8(diffuse), vreinterpretq_u32_u8(specular));
        store(vget_low_u32(pairs.val[0]));
        store(vget_high_u32(pairs.val[0]));
        store(vget_low_u32(pairs.val[1]));
        store(vget_high_u32(pairs.val[1]));
    }
    for (; count; --count, ++in)
    {
        const uint8x8_t c = vreinterpret_u8_u32(vdup_n_u32(*in));
        const uint8x8_t diffuse = twice ? vqadd_u8(c, c) : c, specular = twice ? vshl_n_u8(vqsub_u8(c, vdup_n_u8(128)), 1) : vdup_n_u8(0);
        store(vzip_u32(vreinterpret_u32_u8(diffuse), vreinterpret_u32_u8(specular)).val[0]);
    }
}

// (count and address, the draw: address and stride, double)
void sub_46a4f0(App*, CPU& cpu)
{
    const reg32 *source = at<reg32>(arg(cpu, 1)), *target = at<reg32>(arg(cpu, 2));
    splitColours(source[0], at<uint32_t>(source[1]), at<uint8_t>(target[1]), target[2], arg(cpu, 3) != 0, nullptr);
    ret(cpu, 1);
}

// The alpha of the colours of a draw (count, address and stride; alpha).
void sub_46a600(App*, CPU& cpu)
{
    const reg32* target = at<reg32>(arg(cpu, 1));
    uint8_t* out = at<uint8_t>(target[1]);
    const uint32_t stride = target[2], alpha = arg(cpu, 2) << 24;
    for (uint32_t count = target[0]; count; --count, out += stride)
    {
        uint32_t* p = reinterpret_cast<uint32_t*>(out);
        *p = (*p & 0xffffff) | alpha;
    }
    ret(cpu, 1);
}

// Colours from two arrays into a draw (count, diffuse colours, where to and stride, specular colours, where to and stride).
void sub_459340(App*, CPU& cpu)
{
    const uint32_t *diffuse = at<uint32_t>(arg(cpu, 2)), *specular = at<uint32_t>(arg(cpu, 5));
    uint8_t *a = at<uint8_t>(arg(cpu, 3)), *b = at<uint8_t>(arg(cpu, 6));
    const uint32_t strideA = arg(cpu, 4), strideB = arg(cpu, 7);
    for (int count = int(arg(cpu, 1)); count > 0; --count, a += strideA, b += strideB)
    {
        *reinterpret_cast<uint32_t*>(a) = *diffuse++;
        *reinterpret_cast<uint32_t*>(b) = *specular++;
    }
    ret(cpu);
}

// ---- Reflections ----------------------------------------------------------------------------------------------------

namespace
{

// 0x471b30: a table with straight lines between its 65 values.
inline float32x4_t arcCosine(float32x4_t v)
{
    const float32x4_t one = vdupq_n_f32(1.0f);
    v = vmulq_f32(vaddq_f32(v, one), vdupq_n_f32(32.0f));
    const int32x4_t place = vcvtq_s32_f32(v);
    const float32x4_t share = vsubq_f32(v, vcvtq_f32_s32(place));
    uint32_t i[4];
    lanes(vreinterpretq_u32_s32(place), i);
    const float* table = at<float>(0x4f1f1c);
    const auto pair = [&](int k) { return vld1_f32(table + int32_t(i[k])); };
    const float32x4x2_t ends = vuzpq_f32(vcombine_f32(pair(0), pair(1)), vcombine_f32(pair(2), pair(3)));
    return vmlaq_f32(vmulq_f32(vsubq_f32(one, share), ends.val[0]), share, ends.val[1]);
}

struct Mirror                                           // a vertex of a part of a car that reflects
{
    float   position[3], hit;                           // hit: x of where the line along the normal meets the sphere around the car
    float   raised[3], angle;                           // 5 mm above the surface
    float   u, v;
};

}

// The reflecting parts of a mesh (node, its volume): a second layer of triangles with the surroundings as texture.
void sub_494f70(App*, CPU& cpu)
{
    const reg32 node = arg(cpu, 1), volume = arg(cpu, 2);
    const reg32 shape = word(node + 0xa8);
    if (*at<uint8_t>(node + 1) != 1 || !shape)
        return ret(cpu, 2);
    const float* m = at<float>(node + 0x24);
    const float* eye = at<float>(0x4f3ed8);
    const reg32 setting = word(0x4f3eec);
    const float *settings = at<float>(setting), radius = settings[0], *facing = at<float>(0x4f3ef0);
    const float32x4_t ma = vld1q_f32(m), mb = vld1q_f32(m + 4), mc = vld1q_f32(m + 8);      // m0 to m11
    static std::vector<Mirror> s_mirrors;
    for (int i = 0; i < int(word(shape + 0x3c)); ++i)
    {
        const reg32 part = word(shape + 0x40) + 0x58 * i;
        const char* name = at<char>(word(word(part + 0x28) + 0xc));
        if (strlen(name) > 0x20)
            continue;
        int layer = -1;
        if (strstr(name, at<char>(0x4be944)))           // "(CH[0])"
            layer = 0;
        if (strstr(name, at<char>(0x4d8060)))           // "(CH[1])"
            layer = 1;
        if (layer < 0)
            continue;
        const int triangles = int(word(part + 0x4c)), vertices = int(word(part + 0x2c));
        *at<reg32>(0x4f3f00) += triangles * 3;
        const reg32 target = word(0x4f3ee4 + 4 * layer);
        memcpy(at<reg32>(target + 0xc), at<reg32>(volume), 11 * 4);
        if (int(s_mirrors.size()) < vertices + 3)
            s_mirrors.resize(vertices + 3);
        Mirror* const mirrors = s_mirrors.data();
        const float *p = at<float>(word(part + 0x30)), *n = at<float>(word(part + 0x3c));
        for (int j = 0; j < vertices; j += 4, p += 12, n += 16)         // (may read a little beyond the last one)
        {
            const float32x2_t a0 = vget_low_f32(ma), a1 = vget_high_f32(ma), b0 = vget_low_f32(mb), b1 = vget_high_f32(mb), c0 = vget_low_f32(mc),
                              c1 = vget_high_f32(mc);
            const auto turn = [&](const float32x4_t& x, const float32x4_t& y, const float32x4_t& z, float32x4_t (&out)[3]) {
                out[0] = vmlaq_lane_f32(vmlaq_lane_f32(vmulq_lane_f32(z, b1, 0), y, a1, 1), x, a0, 0);
                out[1] = vmlaq_lane_f32(vmlaq_lane_f32(vmulq_lane_f32(x, a0, 1), z, b1, 1), y, b0, 0);
                out[2] = vmlaq_lane_f32(vmlaq_lane_f32(vmulq_lane_f32(x, a1, 0), z, c0, 0), y, b0, 1);
            };
            const float32x4_t zero = vdupq_n_f32(0.0f), one = vdupq_n_f32(1.0f);
            float32x4_t position[3], a[3], d[3], raised[3];
            const float32x4x3_t from = vld3q_f32(p);
            turn(from.val[0], from.val[1], from.val[2], position);
            position[0] = vaddq_f32(position[0], vdupq_lane_f32(c0, 1));
            position[1] = vaddq_f32(position[1], vdupq_lane_f32(c1, 0));
            position[2] = vaddq_f32(position[2], vdupq_lane_f32(c1, 1));
            const float32x4x4_t normal = vld4q_f32(n);
            turn(normal.val[0], normal.val[1], normal.val[2], a);
            for (int k = 0; k < 3; ++k)
            {
                d[k] = vsubq_f32(position[k], vdupq_n_f32(eye[k]));
                raised[k] = vaddq_f32(position[k], vmulq_n_f32(a[k], 0.005f));
            }
            // 0x494d10: the line d + t * a and the sphere around the eye
            const float32x4_t scale = divide(one, vmlaq_f32(vmlaq_f32(vmulq_f32(a[0], a[0]), a[1], a[1]), a[2], a[2]));
            const float32x4_t b = vmulq_f32(vmlaq_f32(vmlaq_f32(vmulq_f32(d[0], a[0]), d[2], a[2]), d[1], a[1]), scale);
            const float32x4_t square = vmlaq_f32(vmlaq_f32(vmulq_f32(d[0], d[0]), d[1], d[1]), d[2], d[2]);
            const float32x4_t c = vmulq_f32(vsubq_f32(square, vdupq_n_f32(radius * radius)), scale);
            const float32x4_t q = root(vsubq_f32(vmulq_f32(b, b), c));
            float32x4_t t = vsubq_f32(q, b);
            t = vbslq_f32(less(t, zero), vsubq_f32(vnegq_f32(q), b), t);
            float32x4_t x = vaddq_f32(vmulq_f32(t, a[0]), d[0]);
            const float32x4_t y = vaddq_f32(vmulq_f32(t, a[1]), d[1]), z = vaddq_f32(vmulq_f32(t, a[2]), d[2]);
            float32x4_t flat = vmlaq_f32(vmulq_f32(x, x), z, z);
            const uint32x4_t small = less(vsubq_f32(flat, vdupq_n_f32(1e-4f)), zero);
            flat = vbslq_f32(small, one, flat);
            x = vbslq_f32(small, one, x);
            float32x4_t angle = arcCosine(divide(x, root(flat)));
            angle = vbslq_f32(less(z, zero), vsubq_f32(vdupq_n_f32(6.2831854820251465f), angle), angle);
            const float32x4_t u = vmulq_n_f32(angle, 0.15915493667125702f);
            const float32x4_t v = vsubq_f32(vdupq_n_f32(0.5f), vmulq_n_f32(vmulq_n_f32(y, settings[1]), 0.4999000132083893f));
            const float32x4x4_t first = { { position[0], position[1], position[2], x } }, second = { { raised[0], raised[1], raised[2], angle } };
            const float32x4x2_t third = { { u, v } };
            Mirror* const r = mirrors + j;
            vst4q_lane_f32(r[0].position, first, 0), vst4q_lane_f32(r[0].raised, second, 0), vst2q_lane_f32(&r[0].u, third, 0);
            vst4q_lane_f32(r[1].position, first, 1), vst4q_lane_f32(r[1].raised, second, 1), vst2q_lane_f32(&r[1].u, third, 1);
            vst4q_lane_f32(r[2].position, first, 2), vst4q_lane_f32(r[2].raised, second, 2), vst2q_lane_f32(&r[2].u, third, 2);
            vst4q_lane_f32(r[3].position, first, 3), vst4q_lane_f32(r[3].raised, second, 3), vst2q_lane_f32(&r[3].u, third, 3);
        }
        const uint16_t* corner = at<uint16_t>(word(part + 0x50));
        for (int j = 0; j < triangles; ++j, corner += 3)
        {
            const Mirror &a = mirrors[corner[0]], &b = mirrors[corner[1]], &c = mirrors[corner[2]];
            const float x1 = b.position[0] - a.position[0], y1 = b.position[1] - a.position[1], z1 = b.position[2] - a.position[2];
            const float x2 = c.position[0] - b.position[0], y2 = c.position[1] - b.position[1], z2 = c.position[2] - b.position[2];
            const float nx = z2 * y1 - y2 * z1, ny = x2 * z1 - z2 * x1, nz = y2 * x1 - x2 * y1;
            if (int32_t(bits(nz * facing[2] + ny * facing[1] + nx * facing[0])) > 0)
                continue;
            // 0x495450: the triangle, a little above the surface
            float u[3] = { a.u, b.u, c.u };
            if (a.hit + b.hit + c.hit > 0.0f)  // across the seam of the texture
            {
                if (a.angle < 3.1415927410125732f) u[0] += 1.0f;
                if (b.angle < 3.1415927410125732f) u[1] += 1.0f;
                if (c.angle < 3.1415927410125732f) u[2] += 1.0f;
            }
            reg32* t = at<reg32>(target);
            const uint32_t first = t[16], number = t[23];
            t[16] = first + 3;
            t[23] = number + 1;
            uint16_t* indices = at<uint16_t>(t[24]) + 3 * number;
            float *position = at<float>(t[17]) + 3 * first, *uv = at<float>(t[21]) + 2 * first;
            uint32_t *diffuse = at<uint32_t>(t[18]) + first, *specular = at<uint32_t>(t[19]) + first;
            const Mirror* const corners[3] = { &a, &b, &c };
            for (int k = 0; k < 3; ++k)
            {
                const Mirror& r = *corners[k];
                indices[k] = uint16_t(first + k);
                position[3 * k] = r.raised[0];
                position[3 * k + 1] = r.raised[1];
                position[3 * k + 2] = r.raised[2];
                uv[2 * k] = u[k];
                uv[2 * k + 1] = r.v;
                diffuse[k] = word(setting + 0x28);
                specular[k] = 0xff000000;
            }
        }
    }
    ret(cpu, 2);
}

}

}
