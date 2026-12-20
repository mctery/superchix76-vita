// The lights that reach a mesh and what they add to its colours (see mesh.h). A track can have over a hundred lamps, and every mesh of a
// picture asks for the ones that reach it.
#include "mesh.h"
#include "neon.h"

#include <platform/log.h>

#include <algorithm>
#include <cmath>

namespace sc76
{

void sub_460470_guest(App* app, CPU& cpu);

namespace native
{

namespace
{

inline uint16x4_t wide(uint32_t bytes)  { return vget_low_u16(vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(bytes)))); }
inline uint32_t half(uint32_t colour)   { return colour >> 1 & 0x7f7f7f7f; }
inline uint16x8_t shiftSigned(uint16x8_t v)     { return vreinterpretq_u16_s16(vshrq_n_s16(vreinterpretq_s16_u16(v), 7)); }
inline uint8x8_t pack(uint16x8_t v)             { return vqmovun_s16(vreinterpretq_s16_u16(v)); }

inline uint32_t product(uint32_t a, uint32_t b)         // 0x4717d0
{
    const uint16x4_t v = vshr_n_u16(vmul_u16(vadd_u16(wide(a), vdup_n_u16(1)), wide(b)), 8);
    return vget_lane_u32(vreinterpret_u32_u8(pack(vcombine_u16(v, v))), 0);
}

// ---- Which lamps reach a mesh ---------------------------------------------------------------------------------------

// The lamps are in a list; what belongs to the kind of a lamp (radius, colour) is in a structure of its own.
const reg32 LampList = 0x4f1118, MainLight = 0x4f1110, AmbientLight = 0x4f0ed0;

inline reg32 settings(reg32 lamp)       { return word(lamp + 0xb4); }
inline reg32 kindOf(reg32 lamp)         { return word(settings(lamp) + 8); }
inline bool on(reg32 lamp)              { return word(settings(lamp) + 0xc) & 1; }

Lamp readLamp(reg32 lamp)
{
    Lamp l;
    const reg32* s = at<reg32>(settings(lamp));
    l.kind = s[2];
    memcpy(l.place, at<float>(lamp + 0x48), sizeof(l.place));
    memcpy(l.axis, at<float>(lamp + 0x30), sizeof(l.axis));
    memcpy(&l.strength, s + 4, 4);
    l.colour = s[5];
    memcpy(&l.radius, s + 6, 3 * 4);                            // and the angles
    l.zones = word(lamp + 0xbc);
    l.zoneCount = word(lamp + 0xb8);
    return l;
}

// A lamp can have a function of its own, and zones of another kind.
bool known(reg32 lamp)
{
    const reg32 kind = kindOf(lamp);
    return (kind == Lamp::Round || kind == Lamp::Side || kind == Lamp::Cone) && !word(lamp + 0xc4) && knowsZones(word(lamp + 0xbc), word(lamp + 0xb8));
}

// 0x45fbd0, 0x45fb40: do the spheres of the lamp and of the mesh touch?
bool touches(reg32 kind, const float* place, float radius, const float* sphere)
{
    if (kind == Lamp::Side)
        return true;
    const float x = place[0] - sphere[1], y = place[1] - sphere[2], z = place[2] - sphere[3], r = radius + sphere[4];
    const float square = z * z + y * y + x * x;
    return !(r * r - square < 0.0f) && (kind == Lamp::Round || square >= 0.0001f);
}

// The lamps that stand still are read once for each picture, the ones of the cars whenever they are needed.
struct Lamps
{
    enum { MostStill = 512, MostMoving = MostLamps - 1 };
    uint32_t    scene = ~0u;
    int         still = 0, moving = 0;
    bool        usable = false;
    float       x[MostStill + 16], y[MostStill + 16], z[MostStill + 16], r[MostStill + 16];
    reg32       stillOnes[MostStill], movingOnes[MostMoving];

    bool read()
    {
        const uint32_t now = did3d::sceneNumber();
        if (scene == now)
            return usable;
        did3d::settle();                                        // the helper reads them, too
        scene = now;
        still = moving = 0;
        usable = false;
        for (reg32 node = word(LampList); node != LampList; node = word(node))
        {
            const reg32 lamp = node - 0xac, kind = word(node + 0x14);
            if (kind == 1 && on(lamp))
            {
                if (still == MostStill || !known(lamp))
                    return false;
                const float* p = at<float>(lamp + 0x48);
                x[still] = p[0], y[still] = p[1], z[still] = p[2];
                r[still] = kindOf(lamp) == Lamp::Side ? INFINITY : *at<float>(settings(lamp) + 0x18);
                stillOnes[still++] = lamp;
            }
            else if (kind == 0)
            {
                if (moving == MostMoving)
                    return false;
                movingOnes[moving++] = lamp;
            }
        }
        for (int i = still; i < still + 16; ++i)                // the rest of the last vectors: far away
            x[i] = y[i] = z[i] = 1e15f, r[i] = 0;
        return usable = true;
    }
    // Calls use(lamp) for the ones that stand still and reach a mesh.
    template<class Use> void findStill(const float* sphere, const Use& use) const
    {
        const float32x4_t sx = vdupq_n_f32(sphere[1]), sy = vdupq_n_f32(sphere[2]), sz = vdupq_n_f32(sphere[3]), sr = vdupq_n_f32(sphere[4]);
        for (int i = 0; i < still; i += 4)
        {
            const float32x4_t dx = vsubq_f32(vld1q_f32(x + i), sx), dy = vsubq_f32(vld1q_f32(y + i), sy), dz = vsubq_f32(vld1q_f32(z + i), sz);
            const float32x4_t reach = vaddq_f32(vld1q_f32(r + i), sr);
            const float32x4_t left = vsubq_f32(vmulq_f32(reach, reach), vmlaq_f32(vmlaq_f32(vmulq_f32(dz, dz), dy, dy), dx, dx));
            const uint16x4_t near = vmovn_u32(vcgeq_s32(vreinterpretq_s32_f32(left), vdupq_n_s32(0)));
            uint32_t four = vget_lane_u32(vreinterpret_u32_u8(vmovn_u16(vcombine_u16(near, near))), 0);
            for (int k = i; four && k < still; ++k, four >>= 8)
                if (four & 1)
                    use(stillOnes[k]);
        }
    }
} s_lamps;

// ---- What a light adds ----------------------------------------------------------------------------------------------

// A lamp as the mesh sees it, in the mesh's own space.
struct Light
{
    float           place[3], direction[3], reach, inner, outer, slope;     // reach: the square of the radius; the cosines of the angles
    uint32_t        colour;
    uint16_t        strength[4];
    const uint32_t* shade;                      // by the zones of the track, or none
};

// 0x46ce30: the way back from a matrix.
void invert(const float* m, float* out)
{
    out[0] = m[8] * m[4] - m[7] * m[5];
    out[3] = m[6] * m[5] - m[3] * m[8];
    out[6] = m[3] * m[7] - m[6] * m[4];
    out[1] = m[7] * m[2] - m[1] * m[8];
    out[4] = m[8] * m[0] - m[6] * m[2];
    out[7] = m[1] * m[6] - m[7] * m[0];
    out[2] = m[1] * m[5] - m[2] * m[4];
    out[5] = m[3] * m[2] - m[5] * m[0];
    out[8] = m[4] * m[0] - m[3] * m[1];
    const float volume = m[0] * out[0] + out[6] * m[2] + m[1] * out[3];
    if (volume == 0.0f || volume != volume)
        return;
    const float scale = 1.0f / volume;
    for (int i = 0; i < 9; ++i)
        out[i] = scale * out[i];
    for (int i = 0; i < 3; ++i)
        out[9 + i] = -(out[i] * m[9] + out[6 + i] * m[11] + out[3 + i] * m[10]);
}

inline void turn(float* v, const float* m)                      // 0x46bd20
{
    const float x = v[0], y = v[1], z = v[2];
    v[0] = z * m[6] + (y * m[3] + x * m[0]);
    v[1] = z * m[7] + (y * m[4] + x * m[1]);
    v[2] = z * m[8] + (y * m[5] + x * m[2]);
}

// 0x460a90: places a lamp in the space of a mesh (back: the way there).
void place(Light& l, const Mesh& mesh, const Lamp& lamp, const float* back, Bench& bench)
{
    for (int i = 0; i < 3; ++i)
        l.direction[i] = -lamp.axis[i];
    normalise(l.direction, l.direction);
    turn(l.direction, back);
    normalise(l.direction, l.direction);
    l.reach = lamp.radius * lamp.radius;
    l.colour = lamp.colour;
    l.strength[0] = l.strength[1] = l.strength[2] = uint16_t(int32_t(lamp.strength * 16.0f));
    l.strength[3] = 0;
    if (lamp.kind != Lamp::Side)
    {
        memcpy(l.place, lamp.place, sizeof(l.place));
        turn(l.place, back);                                    // 0x46bba0
        for (int i = 0; i < 3; ++i)
            l.place[i] += back[9 + i];
    }
    if (lamp.kind == Lamp::Cone)
    {
        l.inner = float(cos(double(lamp.outer)));
        l.outer = float(cos(double(lamp.inner)));
        l.slope = 1.0f / (l.inner - l.outer);
    }
    l.shade = zoneLight(mesh, lamp, bench);
}

// The angle between the light and the normal (both in bytes) of two vertices, from 0 to 0x3f01, in each of the four colours.
inline uint16x8_t angles(uint8x8_t direction, uint8x8_t normal, uint8x8_t spread0, uint8x8_t spread1)
{
    const int32x4_t sums = vpaddlq_s16(vmull_s8(vreinterpret_s8_u8(direction), vreinterpret_s8_u8(normal)));    // x + y and z of each
    const int16x4_t second = vreinterpret_s16_s32(vuzp_s32(vget_low_s32(sums), vget_high_s32(sums)).val[1]);
    const uint8x8_t a = vreinterpret_u8_s16(vmax_s16(vqadd_s16(vqmovn_s32(sums), second), vdup_n_s16(0)));
    return vreinterpretq_u16_u8(vcombine_u8(vtbl1_u8(a, spread0), vtbl1_u8(a, spread1)));
}

const uint32_t NormalStep = 16;

inline uint32x4_t fourNormals(const uint8_t* p)
{
    uint32x4_t v = vdupq_n_u32(0);
    v = vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p), v, 0);
    v = vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p + NormalStep), v, 1);
    v = vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p + 2 * NormalStep), v, 2);
    return vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p + 3 * NormalStep), v, 3);
}

// 0x469960: the light's colour times its strength, then times the mesh's colour.
inline uint16x8_t colourOn(const Light& l, uint32_t meshColour)
{
    uint16x4_t c = vmul_u16(wide(l.colour), vld1_u16(l.strength));
    c = vshr_n_u16(vmul_u16(vadd_u16(vshr_n_u16(c, 6), vdup_n_u16(1)), wide(meshColour)), 7);
    return vcombine_u16(c, c);
}

inline uint32_t directionBytes(const float* d)                  // 0x45faf0
{
    const auto byte = [](float f) { return uint32_t(uint8_t(std::max(-127, std::min(127, int((f - 0.00781f) * 128.0f))))); };
    return byte(d[0]) | byte(d[1]) << 8 | byte(d[2]) << 16;
}

// Adds the light of a lamp to four vertices: 0x46a010 round, 0x469cb0 a cone with a soft edge.
template<bool Cone> struct Shine
{
    float32x4_t x, y, z, reach, dx, dy, dz, outer, inner, slope;
    uint16x8_t  colour;
    Shine(const Light& l, uint32_t meshColour)
        : x(vdupq_n_f32(l.place[0])), y(vdupq_n_f32(l.place[1])), z(vdupq_n_f32(l.place[2])), reach(vdupq_n_f32(l.reach)), dx(vdupq_n_f32(l.direction[0])),
          dy(vdupq_n_f32(l.direction[1])), dz(vdupq_n_f32(l.direction[2])), outer(vdupq_n_f32(Cone ? l.outer : 0.0f)),
          inner(vdupq_n_f32(Cone ? l.inner : 0.0f)), slope(vdupq_n_f32(Cone ? l.slope : 0.0f)), colour(colourOn(l, meshColour)) {}
    static int32x4_t byte(float32x4_t v)        // 0x45faf0
    {
        const int32x4_t i = vcvtq_s32_f32(vmulq_n_f32(vsubq_f32(v, vdupq_n_f32(0.00781f)), 128.0f));
        return vmaxq_s32(vminq_s32(i, vdupq_n_s32(127)), vdupq_n_s32(-127));
    }
    void operator()(const float* position, const uint8_t* normal, const uint32_t* shade, uint32_t* target) const
    {
        const float32x4x3_t p = vld3q_f32(position);
        const float32x4_t a = vsubq_f32(x, p.val[0]), b = vsubq_f32(y, p.val[1]), c = vsubq_f32(z, p.val[2]);       // to the lamp
        const float32x4_t square = vmlaq_f32(vmlaq_f32(vmulq_f32(c, c), b, b), a, a);
        uint32x4_t lit = notMore(square, reach);
        if (!any(lit))
            return;
        const float32x4_t scale = divide(vdupq_n_f32(1.0f), root(square));
        const float32x4_t u = vmulq_f32(scale, a), v = vmulq_f32(scale, b), w = vmulq_f32(scale, c);
        uint16x4x2_t part;
        if (Cone)
        {
            const float32x4_t cosine = vnegq_f32(vmlaq_f32(vmlaq_f32(vmulq_f32(dz, w), dy, v), dx, u));
            lit = vbicq_u32(lit, less(cosine, outer));
            if (!any(lit))
                return;
            const int32x4_t t = vcvtq_s32_f32(vmulq_n_f32(vmulq_f32(vsubq_f32(cosine, outer), slope), 64.0f));
            const uint16x4_t full = vmovn_u32(vbslq_u32(less(cosine, inner), vreinterpretq_u32_s32(t), vdupq_n_u32(64)));
            part = vzip_u16(full, full);
        }
        uint32x4_t d = vandq_u32(vreinterpretq_u32_s32(byte(u)), vdupq_n_u32(0xff));
        d = vsliq_n_u32(d, vreinterpretq_u32_s32(byte(v)), 8);
        d = vsliq_n_u32(d, vreinterpretq_u32_s32(byte(w)), 16);
        const uint8x16_t direction = vreinterpretq_u8_u32(vbicq_u32(d, vdupq_n_u32(0xff000000)));
        const uint8x16_t n = vreinterpretq_u8_u32(fourNormals(normal));
        const uint8x8_t spread0 = vcreate_u8(0x0302010001000100ull), spread1 = vcreate_u8(0x0706050405040504ull);
        uint16x8_t low = vmulq_u16(vshrq_n_u16(angles(vget_low_u8(direction), vget_low_u8(n), spread0, spread1), 7), colour);
        uint16x8_t high = vmulq_u16(vshrq_n_u16(angles(vget_high_u8(direction), vget_high_u8(n), spread0, spread1), 7), colour);
        if (Cone)
        {
            const uint16x4_t one = part.val[0], two = part.val[1];
            const uint32x2x2_t first = vzip_u32(vreinterpret_u32_u16(one), vreinterpret_u32_u16(one)), last = vzip_u32(vreinterpret_u32_u16(two),
                                                                                                                       vreinterpret_u32_u16(two));
            low = vshrq_n_u16(vmulq_u16(shiftSigned(low), vreinterpretq_u16_u32(vcombine_u32(first.val[0], first.val[1]))), 6);
            high = vshrq_n_u16(vmulq_u16(shiftSigned(high), vreinterpretq_u16_u32(vcombine_u32(last.val[0], last.val[1]))), 6);
        }
        if (shade)
        {
            const uint8x16_t s = vreinterpretq_u8_u32(vld1q_u32(shade));
            const uint16x8_t unit = vdupq_n_u16(1);
            low = vmulq_u16(Cone ? low : shiftSigned(low), vaddw_u8(unit, vget_low_u8(s)));
            high = vmulq_u16(Cone ? high : shiftSigned(high), vaddw_u8(unit, vget_high_u8(s)));
        }
        if (!Cone || shade)
            low = vshrq_n_u16(low, 7), high = vshrq_n_u16(high, 7);
        const uint32x4_t light = vandq_u32(vreinterpretq_u32_u8(vcombine_u8(pack(low), pack(high))), lit);
        vst1q_u32(target, vreinterpretq_u32_u8(vqaddq_u8(vreinterpretq_u8_u32(vld1q_u32(target)), vreinterpretq_u8_u32(light))));
    }
};

template<bool Cone> void shine(const Mesh& m, const Light& l, uint32_t* target)
{
    const Shine<Cone> four(l, m.colour);
    const float* position = m.positions;
    const uint8_t* normal = m.normals;
    uint32_t i = 0;
    for (; i + 4 <= m.vertexCount; i += 4, position += 12, normal += 4 * NormalStep)
        four(position, normal, l.shade ? l.shade + i : nullptr, target + i);
    if (const uint32_t rest = m.vertexCount - i)
    {
        float positions[12];
        uint8_t normals[4 * NormalStep];
        uint32_t shades[4], colours[4];
        for (uint32_t k = 0; k < 4; ++k)                        // the last one again in the places that are left
        {
            const uint32_t j = std::min(k, rest - 1);
            memcpy(positions + 3 * k, position + 3 * j, 12);
            memcpy(normals + k * NormalStep, normal + j * NormalStep, 4);
            colours[k] = target[i + j];
            if (l.shade)
                shades[k] = l.shade[i + j];
        }
        four(positions, normals, l.shade ? shades : nullptr, colours);
        memcpy(target + i, colours, rest * 4);
    }
}

// 0x469720: adds light that comes from one side.
void shineFromSide(const Mesh& m, const Light& l, uint32_t* target)
{
    const uint8x8_t d = vreinterpret_u8_u32(vdup_n_u32(directionBytes(l.direction)));
    const uint16x8_t colour = colourOn(l, m.colour), unit = vdupq_n_u16(1);
    const uint8x8_t spread0 = vcreate_u8(0x0302010001000100ull), spread1 = vcreate_u8(0x0706050405040504ull);
    const uint8_t* normal = m.normals;
    const auto two = [&](uint32x2_t n, uint32x2_t t, const uint32_t* shade, bool both) {
        uint16x8_t v = vmulq_u16(vshrq_n_u16(angles(d, vreinterpret_u8_u32(n), spread0, spread1), 7), colour);
        if (shade)
            v = vmulq_u16(shiftSigned(v), vaddw_u8(unit, vreinterpret_u8_u32(both ? vld1_u32(shade) : vld1_dup_u32(shade))));
        return vreinterpret_u32_u8(vqadd_u8(vreinterpret_u8_u32(t), pack(vshrq_n_u16(v, 7))));
    };
    uint32_t i = 0;
    for (; i + 2 <= m.vertexCount; i += 2, normal += 2 * NormalStep)
    {
        const uint32x2_t n = vld1_lane_u32(reinterpret_cast<const uint32_t*>(normal + NormalStep), vld1_dup_u32(reinterpret_cast<const uint32_t*>(normal)), 1);
        vst1_u32(target + i, two(n, vld1_u32(target + i), l.shade ? l.shade + i : nullptr, true));
    }
    if (i < m.vertexCount)
        vst1_lane_u32(target + i, two(vld1_dup_u32(reinterpret_cast<const uint32_t*>(normal)), vld1_dup_u32(target + i),
                                      l.shade ? l.shade + i : nullptr, false), 0);
}

// 0x46a310: the light of the surroundings plus the main light, darker or brighter by the zones of the track.
void daylight(const Mesh& m, const Light& l, uint32_t* out)
{
    const uint16x4_t a = wide(half(m.ambient));
    uint16x4_t c = vshr_n_u16(vmul_u16(wide(half(m.colour)), vld1_u16(l.strength)), 4);
    c = vadd_u16(vshr_n_u16(vmul_u16(c, wide(half(l.colour))), 7), vdup_n_u16(1));
    const uint16x8_t ambient = vcombine_u16(a, a), colour = vcombine_u16(c, c), unit = vdupq_n_u16(1);
    const uint8x8_t direction = vreinterpret_u8_u32(vdup_n_u32(directionBytes(l.direction)));
    const uint8x8_t spread0 = vcreate_u8(l.shade ? 0x0302010001000100ull : 0x0100010001000100ull);
    const uint8x8_t spread1 = vcreate_u8(l.shade ? 0x0706050405040504ull : 0x0504050405040504ull);
    const uint8_t* normal = m.normals;
    const auto two = [&](uint32x2_t n, const uint32_t* shade, bool both) {
        uint16x8_t v = angles(direction, vreinterpret_u8_u32(n), spread0, spread1);
        v = vaddq_u16(shiftSigned(vmulq_u16(shiftSigned(v), colour)), ambient);
        if (shade)
            v = vshrq_n_u16(vmulq_u16(v, vaddw_u8(unit, vreinterpret_u8_u32(both ? vld1_u32(shade) : vld1_dup_u32(shade)))), 7);
        return vreinterpret_u32_u8(pack(v));
    };
    uint32_t i = 0;
    for (; i + 2 <= m.vertexCount; i += 2, normal += 2 * NormalStep)
    {
        const uint32x2_t n = vld1_lane_u32(reinterpret_cast<const uint32_t*>(normal + NormalStep), vld1_dup_u32(reinterpret_cast<const uint32_t*>(normal)), 1);
        vst1_u32(out + i, two(n, l.shade ? l.shade + i : nullptr, true));
    }
    if (i < m.vertexCount)
        vst1_lane_u32(out + i, two(vld1_dup_u32(reinterpret_cast<const uint32_t*>(normal)), l.shade ? l.shade + i : nullptr, false), 0);
}

// a = a + b, at most full
void add(uint32_t* a, const uint32_t* b, uint32_t count)
{
    uint32_t i = 0;
    for (; i + 4 <= count; i += 4)
        vst1q_u32(a + i, vreinterpretq_u32_u8(vqaddq_u8(vreinterpretq_u8_u32(vld1q_u32(a + i)), vreinterpretq_u8_u32(vld1q_u32(b + i)))));
    for (; i < count; ++i)
        a[i] = vget_lane_u32(vreinterpret_u32_u8(vqadd_u8(vreinterpret_u8_u32(vdup_n_u32(a[i])), vreinterpret_u8_u32(vdup_n_u32(b[i])))), 0);
}

}

// The game's thread: what the colours of a mesh depend on (material: its colours). Its sphere and its vertices are in already.
bool gatherLamps(Mesh& mesh, Lamp* lamps, reg32 material)
{
    if (!s_lamps.read())
        return false;
    mesh.scene = s_lamps.scene;
    mesh.ambient = product(word(material + 4), word(AmbientLight));
    mesh.colour = word(material + 8);
    mesh.main = word(MainLight);
    mesh.mainLamp = mesh.fresh && mesh.main;
    uint32_t n = 0;
    if (mesh.mainLamp)
    {
        if (!known(mesh.main))
            return false;
        lamps[n++] = readLamp(mesh.main);
    }
    for (int i = 0; i < s_lamps.moving; ++i)
    {
        const reg32 lamp = s_lamps.movingOnes[i];
        if (!on(lamp) || !touches(kindOf(lamp), at<float>(lamp + 0x48), *at<float>(settings(lamp) + 0x18), mesh.sphere))
            continue;
        if (!known(lamp))
            return false;
        lamps[n++] = readLamp(lamp);
    }
    mesh.lamps = lamps;
    mesh.lampCount = n;
    return true;
}

// 0x460470: the colours of a mesh.
void light(const Mesh& mesh, uint8_t* out, uint32_t stride, Bench& bench)
{
    float back[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
    bool inverted = !mesh.placed;
    Light l;
    const auto see = [&](const Lamp& lamp) {
        if (!inverted)
            invert(mesh.world, back);
        inverted = true;
        place(l, mesh, lamp, back, bench);
    };
    const auto shineOn = [&](const Lamp& lamp, uint32_t* target) {
        see(lamp);
        lamp.kind == Lamp::Side ? shineFromSide(mesh, l, target) : lamp.kind == Lamp::Cone ? shine<true>(mesh, l, target) : shine<false>(mesh, l, target);
    };
    const uint32_t count = mesh.vertexCount;
    if (mesh.fresh)
    {
        if (mesh.mainLamp)
        {
            see(mesh.lamps[0]);
            daylight(mesh, l, mesh.own);
        }
        else
            std::fill_n(mesh.own, count, half(mesh.ambient) & 0xffffff);
        s_lamps.findStill(mesh.sphere, [&](reg32 address) {
            if (address == mesh.main)
                return;
            const Lamp lamp = readLamp(address);
            if (lamp.kind != Lamp::Cone || touches(lamp.kind, lamp.place, lamp.radius, mesh.sphere))
                shineOn(lamp, mesh.own);
        });
    }
    const uint32_t* result = mesh.own;
    const uint32_t first = mesh.mainLamp ? 1 : 0;
    if (mesh.lampCount > first)                         // the lamps of the cars, only for this picture
    {
        uint32_t* const sum = bench.sum.of(count);
        std::fill_n(sum, count, 0u);
        for (uint32_t i = first; i < mesh.lampCount; ++i)
            shineOn(mesh.lamps[i], sum);
        add(sum, mesh.own, count);
        result = sum;
    }
    splitColours(count, result, out, stride, mesh.alphas ? nullptr : &mesh.alpha);
    if (mesh.alphas)                                    // 0x471890, 0x46a5b0
        for (uint32_t i = 0; i < count; ++i, out += stride)
            out[3] = uint8_t(mesh.alphas[i] * (mesh.alpha + 1) >> 8);
}

// The colours of something that is not drawn as a mesh (colours of the material, request): the place of a car, to see how bright it is
// there (0x415600).
void sub_460470(App* app, CPU& cpu)
{
    static Bench s_bench;
    static Lamp s_room[MostLamps];
    const reg32* m = at<reg32>(arg(cpu, 2));
    const reg32* kind = at<reg32>(m[5]);
    Mesh mesh;
    mesh.vertexCount = m[7];
    mesh.positions = at<float>(m[8]);
    mesh.normals = at<uint8_t>(m[10] + 0xc);
    mesh.own = at<uint32_t>(m[12]);
    mesh.alphas = m[16] ? at<uint8_t>(m[16]) : nullptr;
    mesh.alpha = uint32_t(int32_t(*at<float>(m[4] + 0x10) * 255.0f));
    mesh.fresh = kind[1] == 4 || (kind[1] == 2 && !kind[2]) || (kind[1] == 3 && !((kind[3] - 1) & kind[2]));
    mesh.placed = m[1] != 0;
    if (mesh.placed)
        memcpy(mesh.world, at<float>(m[1]), sizeof(mesh.world));
    memcpy(mesh.sphere, at<float>(m[3]), sizeof(mesh.sphere));
    if (m[2] || m[9] != 12 || m[11] != NormalStep || m[13] != 4 || !gatherLamps(mesh, s_room, arg(cpu, 1)))
    {
        did3d::settle();
        return sub_460470_guest(app, cpu);
    }
    light(mesh, at<uint8_t>(m[14]), m[15], s_bench);
    ret(cpu, 1);
}

}

}
