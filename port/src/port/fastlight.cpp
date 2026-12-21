// What the zones of the track do to the light of a mesh (see mesh.h), the colours of its vertices, and the reflections on the cars.
#include "mesh.h"
#include "neon.h"

#include <platform/log.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace sc76
{

namespace native
{

namespace
{

// ---- Light zones ----------------------------------------------------------------------------------------------------

// Each entry of a set of zones is a function and its data; this one (0x498c90) darkens or brightens what lies in a polygon on the ground.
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
void lightZone(const Zone& zone, const Mesh& mesh, uint32_t* out)
{
    const float32x4_t one = vdupq_n_f32(1.0f), two = vdupq_n_f32(2.0f), zero = vdupq_n_f32(0.0f);
    const float *in = mesh.positions, *m = mesh.placed ? mesh.world : nullptr;
    for (uint32_t i = 0; i < mesh.vertexCount; i += 4, in += 12)
    {
        const uint32_t n = std::min<uint32_t>(4, mesh.vertexCount - i);
        float last[12];
        if (n < 4)
            for (uint32_t k = 0; k < 4; ++k)                        // the first one again in the places that are left
                memcpy(last + 3 * k, in + (k < n ? 3 * k : 0), 12);
        const float32x4x3_t p = vld3q_f32(n < 4 ? last : in);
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

// Nearly all zones are far from a mesh, and there are many meshes.
void readCircles(Circles& c, reg32 list, reg32 count, uint32_t scene)
{
    if (c.entries == list && c.count == count && c.scene == scene)
        return;
    const reg32* entry = at<reg32>(list);
    for (reg32 i = 0; i < count; ++i, entry += 3)
    {
        const float* zone = at<float>(entry[1] + 0x34);
        c.x[i] = zone[0], c.z[i] = zone[2], c.r[i] = zone[3];
    }
    for (reg32 i = count; i < count + 16; ++i)                  // the rest of the last vectors: far away
        c.x[i] = c.z[i] = 1e15f, c.r[i] = 0;
    c.entries = list, c.count = count, c.scene = scene;
}

}

// Whether all zones of a set are ones that zoneLight knows.
bool knowsZones(reg32 list, reg32 count)
{
    static struct { reg32 list, count; bool known; } s_sets[8];     // asked for before
    static uint32_t s_next = 0;
    if (!count)
        return true;
    for (const auto& s : s_sets)
        if (s.list == list && s.count == count)
            return s.known;
    bool known = count <= Circles::Most;
    for (reg32 i = 0; i < count && known; ++i)
        known = word(list + 12 * i) == LightZone;
    s_sets[s_next++ % 8] = { list, count, known };
    return known;
}

// 0x460960: the light of the zones on a mesh.
const uint32_t* zoneLight(const Mesh& mesh, const Lamp& lamp, Bench& bench)
{
    const reg32 count = lamp.zoneCount, list = lamp.zones;
    if (!count)
        return nullptr;
    const float* const sphere = mesh.sphere;
    const Circles& circles = bench.circles;
    readCircles(bench.circles, list, count, mesh.scene);
    const float32x4_t sx = vdupq_n_f32(sphere[1]), sz = vdupq_n_f32(sphere[3]), sr = vdupq_n_f32(sphere[4]);
    uint32_t* colours = nullptr;
    for (reg32 i = 0; i < count; i += 4)
    {
        const float32x4_t dx = vsubq_f32(vld1q_f32(circles.x + i), sx), dz = vsubq_f32(vld1q_f32(circles.z + i), sz);
        const float32x4_t reach = vaddq_f32(vld1q_f32(circles.r + i), sr);
        const uint16x4_t near = vmovn_u32(vcleq_s32(vreinterpretq_s32_f32(vmlsq_f32(vmlaq_f32(vmulq_f32(dz, dz), dx, dx), reach, reach)), vdupq_n_s32(0)));
        uint32_t four = vget_lane_u32(vreinterpret_u32_u8(vmovn_u16(vcombine_u16(near, near))), 0);
        for (reg32 k = i; four && k < count; ++k, four >>= 8)
        {
            if (!(four & 1))
                continue;
            const Zone zone(word(list + 12 * k + 4));
            if (!zone.touches(sphere))
                continue;
            if (!colours)
                lightZone(zone, mesh, colours = bench.zones.of(2 * mesh.vertexCount));
            else
            {
                lightZone(zone, mesh, colours + mesh.vertexCount);
                multiply(colours, colours + mesh.vertexCount, mesh.vertexCount);
            }
        }
    }
    return colours;
}

// ---- Colours of a draw ----------------------------------------------------------------------------------------------

// 0x46a4f0: colours with 128 as full light into a draw (diffuse, specular), doubled: the part above goes into the specular colour, whose
// alpha is the fog and stays. With an alpha for the diffuse colours, too.
void splitColours(uint32_t count, const uint32_t* in, uint8_t* out, uint32_t stride, const uint32_t* alpha)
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
        const uint8x16_t diffuse = vqaddq_u8(c, c), specular = vshlq_n_u8(vqsubq_u8(c, vdupq_n_u8(128)), 1);
        const uint32x4x2_t pairs = vzipq_u32(vreinterpretq_u32_u8(diffuse), vreinterpretq_u32_u8(specular));
        store(vget_low_u32(pairs.val[0]));
        store(vget_high_u32(pairs.val[0]));
        store(vget_low_u32(pairs.val[1]));
        store(vget_high_u32(pairs.val[1]));
    }
    for (; count; --count, ++in)
    {
        const uint8x8_t c = vreinterpret_u8_u32(vdup_n_u32(*in));
        const uint8x8_t diffuse = vqadd_u8(c, c), specular = vshl_n_u8(vqsub_u8(c, vdup_n_u8(128)), 1);
        store(vzip_u32(vreinterpret_u32_u8(diffuse), vreinterpret_u32_u8(specular)).val[0]);
    }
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

// strstr for a name of at most 32 letters: the C library's prepares tables first, which took longer than the search.
inline bool contains(const char* text, size_t length, const char* part)
{
    const size_t n = strlen(part);
    for (size_t i = 0; i + n <= length; ++i)
        if (text[i] == part[0] && !memcmp(text + i, part, n))
            return true;
    return !n;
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
        const size_t length = strnlen(name, 0x21);
        if (length > 0x20)
            continue;
        int layer = -1;
        if (contains(name, length, at<char>(0x4be944)))         // "(CH[0])"
            layer = 0;
        if (contains(name, length, at<char>(0x4d8060)))         // "(CH[1])"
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
