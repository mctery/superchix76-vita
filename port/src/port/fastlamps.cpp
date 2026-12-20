// The lights of a mesh, written natively (see fastdraw.cpp): 0x460470 and the lamps it calls. A track can have over a hundred
// lamps, and every mesh of a picture asks for the ones that reach it.
#include "did3d.h"
#include "guestcode.h"

#include <algorithm>
#include <cmath>

namespace sc76
{

void sub_460470_guest(App* app, CPU& cpu);
void sub_460960(App* app, CPU& cpu);
void sub_460a90(App* app, CPU& cpu);
void sub_460d50(App* app, CPU& cpu);
void sub_46a5b0(App* app, CPU& cpu);
void sub_46bd20(App* app, CPU& cpu);
void sub_46ce30(App* app, CPU& cpu);
void sub_46d4d0(App* app, CPU& cpu);
void sub_471890(App* app, CPU& cpu);

namespace native
{

void splitColours(uint32_t count, const uint32_t* in, uint8_t* out, uint32_t stride, bool twice, const uint32_t* alpha);   // fastlight.cpp

namespace
{

inline uint16x4_t wide(uint32_t bytes)  { return vget_low_u16(vmovl_u8(vreinterpret_u8_u32(vdup_n_u32(bytes)))); }

// ---- Which lamps reach a mesh ---------------------------------------------------------------------------------------

// The lamps are in a list; what belongs to the kind of a lamp (radius, colour) is in a structure of its own.
const reg32 LampList = 0x4f1118, MainLight = 0x4f1110, AmbientLight = 0x4f0ed0, Tests = 0x4c4758, SphereTest = 0x45fbd0;

inline reg32 settings(reg32 lamp)       { return word(lamp + 0xb4); }
inline bool on(reg32 lamp)              { return word(settings(lamp) + 0xc) & 1; }
inline reg32 test(reg32 lamp)           { return word(Tests + 4 * word(settings(lamp) + 8)); }

// 0x45fbd0: do the spheres of the lamp and of the mesh touch?
inline bool touches(reg32 lamp, const float* sphere)
{
    const float *p = at<float>(lamp + 0x48);
    const float x = p[0] - sphere[1], y = p[1] - sphere[2], z = p[2] - sphere[3], r = *at<float>(settings(lamp) + 0x18) + sphere[4];
    return !(r * r - (z * z + y * y + x * x) < 0.0f);
}

// The lamps that stand still are read once for each picture, the ones of the cars whenever they are needed.
struct Lamps
{
    enum { MostStill = 512, MostMoving = 64 };
    uint32_t    scene = ~0u;
    int         still = 0, moving = 0;
    bool        tooMany = false;
    float       x[MostStill + 16], y[MostStill + 16], z[MostStill + 16], r[MostStill + 16];
    reg32       stillOnes[MostStill], movingOnes[MostMoving];
    uint8_t     near[MostStill + 16];

    bool read()
    {
        const uint32_t now = did3d::sceneNumber();
        if (scene == now)
            return !tooMany;
        scene = now;
        still = moving = 0;
        tooMany = false;
        for (reg32 node = word(LampList); node != LampList; node = word(node))
        {
            const reg32 lamp = node - 0xac, kind = word(node + 0x14);
            if (kind == 1 && on(lamp))
            {
                if (still == MostStill)
                    return !(tooMany = true);
                const float* p = at<float>(lamp + 0x48);
                x[still] = p[0], y[still] = p[1], z[still] = p[2];
                r[still] = test(lamp) == SphereTest ? *at<float>(settings(lamp) + 0x18) : INFINITY;    // others have a test of their own
                stillOnes[still++] = lamp;
            }
            else if (kind == 0)
            {
                if (moving == MostMoving)
                    return !(tooMany = true);
                movingOnes[moving++] = lamp;
            }
        }
        for (int i = still; i < still + 16; ++i)                // the rest of the last vectors: far away
            x[i] = y[i] = z[i] = 1e15f, r[i] = 0;
        return true;
    }
    void findStill(const float* sphere)                         // near: not 0 for those that may touch the mesh
    {
        const float32x4_t sx = vdupq_n_f32(sphere[1]), sy = vdupq_n_f32(sphere[2]), sz = vdupq_n_f32(sphere[3]), sr = vdupq_n_f32(sphere[4]);
        const auto four = [&](int i) {
            const float32x4_t dx = vsubq_f32(vld1q_f32(x + i), sx), dy = vsubq_f32(vld1q_f32(y + i), sy), dz = vsubq_f32(vld1q_f32(z + i), sz);
            const float32x4_t reach = vaddq_f32(vld1q_f32(r + i), sr);
            const float32x4_t left = vsubq_f32(vmulq_f32(reach, reach), vmlaq_f32(vmlaq_f32(vmulq_f32(dz, dz), dy, dy), dx, dx));
            return vmovn_u32(vcgeq_s32(vreinterpretq_s32_f32(left), vdupq_n_s32(0)));
        };
        for (int i = 0; i < still; i += 16)
        {
            const uint16x4_t a = four(i), b = four(i + 4), c = four(i + 8), d = four(i + 12);
            vst1q_u8(near + i, vcombine_u8(vmovn_u16(vcombine_u16(a, b)), vmovn_u16(vcombine_u16(c, d))));
        }
    }
} s_lamps;

// ---- What a light adds ----------------------------------------------------------------------------------------------

// The angle between the light and the normal (both in bytes) of two vertices, from 0 to 0x3f01, in each of the four colours.
inline uint16x8_t angles(uint8x8_t direction, uint8x8_t normal, uint8x8_t spread0, uint8x8_t spread1)
{
    const int32x4_t sums = vpaddlq_s16(vmull_s8(vreinterpret_s8_u8(direction), vreinterpret_s8_u8(normal)));    // x + y and z of each
    const int16x4_t second = vreinterpret_s16_s32(vuzp_s32(vget_low_s32(sums), vget_high_s32(sums)).val[1]);
    const uint8x8_t a = vreinterpret_u8_s16(vmax_s16(vqadd_s16(vqmovn_s32(sums), second), vdup_n_s16(0)));
    return vreinterpretq_u16_u8(vcombine_u8(vtbl1_u8(a, spread0), vtbl1_u8(a, spread1)));
}

inline uint16x8_t shiftSigned(uint16x8_t v)     { return vreinterpretq_u16_s16(vshrq_n_s16(vreinterpretq_s16_u16(v), 7)); }
inline uint8x8_t pack(uint16x8_t v)             { return vqmovun_s16(vreinterpretq_s16_u16(v)); }

inline uint32x4_t gather(const uint8_t* p, uint32_t stride)
{
    uint32x4_t v = vdupq_n_u32(0);
    v = vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p), v, 0);
    v = vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p + stride), v, 1);
    v = vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p + 2 * stride), v, 2);
    return vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p + 3 * stride), v, 3);
}

enum Lamp { Round, Cone, SoftCone };            // 0x46a010, 0x4699a0, 0x469cb0

// Adds the light of a lamp to four vertices.
template<Lamp Kind> struct Shine
{
    float32x4_t x, y, z, reach, dx, dy, dz, outer, inner, slope;
    uint16x8_t  colour;
    explicit Shine(const float* l, uint32_t meshColour)
        : x(vdupq_n_f32(l[0])), y(vdupq_n_f32(l[1])), z(vdupq_n_f32(l[2])), reach(vdupq_n_f32(l[7])), dx(vdupq_n_f32(l[3])),
          dy(vdupq_n_f32(l[4])), dz(vdupq_n_f32(l[5])), outer(vdupq_n_f32(l[9])), inner(vdupq_n_f32(l[8])), slope(vdupq_n_f32(l[10]))
    {
        // 0x469960: the light's colour times the strength, then times the mesh's colour
        uint32_t light;
        memcpy(&light, l + 11, 4);
        uint16x4_t c = vmul_u16(wide(light), vld1_u16(reinterpret_cast<const uint16_t*>(l + 12)));
        c = vshr_n_u16(vmul_u16(vadd_u16(vshr_n_u16(c, 6), vdup_n_u16(1)), wide(meshColour)), 7);
        colour = vcombine_u16(c, c);
    }
    static int32x4_t byte(float32x4_t v)        // 0x45faf0
    {
        const int32x4_t i = vcvtq_s32_f32(vmulq_n_f32(vsubq_f32(v, vdupq_n_f32(0.00781f)), 128.0f));
        return vmaxq_s32(vminq_s32(i, vdupq_n_s32(127)), vdupq_n_s32(-127));
    }
    void operator()(const uint8_t* position, uint32_t step, const uint8_t* normal, uint32_t normalStep, const uint8_t* shade, uint32_t shadeStep,
                    uint8_t* target, uint32_t targetStep) const
    {
        float32x4x3_t p;
        p.val[0] = p.val[1] = p.val[2] = vdupq_n_f32(0.0f);
        p = vld3q_lane_f32(reinterpret_cast<const float*>(position), p, 0);
        p = vld3q_lane_f32(reinterpret_cast<const float*>(position + step), p, 1);
        p = vld3q_lane_f32(reinterpret_cast<const float*>(position + 2 * step), p, 2);
        p = vld3q_lane_f32(reinterpret_cast<const float*>(position + 3 * step), p, 3);
        const float32x4_t a = vsubq_f32(x, p.val[0]), b = vsubq_f32(y, p.val[1]), c = vsubq_f32(z, p.val[2]);       // to the lamp
        const float32x4_t square = vmlaq_f32(vmlaq_f32(vmulq_f32(c, c), b, b), a, a);
        uint32x4_t lit = notMore(square, reach);
        if (!any(lit))
            return;
        const float32x4_t scale = divide(vdupq_n_f32(1.0f), root(square));
        const float32x4_t u = vmulq_f32(scale, a), v = vmulq_f32(scale, b), w = vmulq_f32(scale, c);
        uint16x4x2_t part;
        if (Kind != Round)
        {
            const float32x4_t cosine = vnegq_f32(vmlaq_f32(vmlaq_f32(vmulq_f32(dz, w), dy, v), dx, u));
            lit = vbicq_u32(lit, less(cosine, outer));
            if (!any(lit))
                return;
            if (Kind == SoftCone)
            {
                const int32x4_t t = vcvtq_s32_f32(vmulq_n_f32(vmulq_f32(vsubq_f32(cosine, outer), slope), 64.0f));
                const uint16x4_t full = vmovn_u32(vbslq_u32(less(cosine, inner), vreinterpretq_u32_s32(t), vdupq_n_u32(64)));
                part = vzip_u16(full, full);
            }
        }
        uint32x4_t d = vandq_u32(vreinterpretq_u32_s32(byte(u)), vdupq_n_u32(0xff));
        d = vsliq_n_u32(d, vreinterpretq_u32_s32(byte(v)), 8);
        d = vsliq_n_u32(d, vreinterpretq_u32_s32(byte(w)), 16);
        const uint8x16_t direction = vreinterpretq_u8_u32(vbicq_u32(d, vdupq_n_u32(0xff000000)));
        const uint8x16_t n = vreinterpretq_u8_u32(gather(normal, normalStep));
        const uint8x8_t spread0 = vcreate_u8(0x0302010001000100ull), spread1 = vcreate_u8(0x0706050405040504ull);
        uint16x8_t low = vmulq_u16(vshrq_n_u16(angles(vget_low_u8(direction), vget_low_u8(n), spread0, spread1), 7), colour);
        uint16x8_t high = vmulq_u16(vshrq_n_u16(angles(vget_high_u8(direction), vget_high_u8(n), spread0, spread1), 7), colour);
        if (Kind == SoftCone)
        {
            const uint16x4_t one = part.val[0], two = part.val[1];
            const uint32x2x2_t first = vzip_u32(vreinterpret_u32_u16(one), vreinterpret_u32_u16(one)), last = vzip_u32(vreinterpret_u32_u16(two),
                                                                                                                       vreinterpret_u32_u16(two));
            low = vshrq_n_u16(vmulq_u16(shiftSigned(low), vreinterpretq_u16_u32(vcombine_u32(first.val[0], first.val[1]))), 6);
            high = vshrq_n_u16(vmulq_u16(shiftSigned(high), vreinterpretq_u16_u32(vcombine_u32(last.val[0], last.val[1]))), 6);
        }
        if (shade)
        {
            const uint8x16_t s = vreinterpretq_u8_u32(gather(shade, shadeStep));
            const uint16x8_t unit = vdupq_n_u16(1);
            low = vmulq_u16(Kind == SoftCone ? low : shiftSigned(low), vaddw_u8(unit, vget_low_u8(s)));
            high = vmulq_u16(Kind == SoftCone ? high : shiftSigned(high), vaddw_u8(unit, vget_high_u8(s)));
        }
        if (Kind != SoftCone || shade)
            low = vshrq_n_u16(low, 7), high = vshrq_n_u16(high, 7);
        const uint32x4_t light = vandq_u32(vreinterpretq_u32_u8(vcombine_u8(pack(low), pack(high))), lit);
        const uint32x4_t sum = vreinterpretq_u32_u8(vqaddq_u8(vreinterpretq_u8_u32(gather(target, targetStep)), vreinterpretq_u8_u32(light)));
        vst1q_lane_u32(reinterpret_cast<uint32_t*>(target), sum, 0);
        vst1q_lane_u32(reinterpret_cast<uint32_t*>(target + targetStep), sum, 1);
        vst1q_lane_u32(reinterpret_cast<uint32_t*>(target + 2 * targetStep), sum, 2);
        vst1q_lane_u32(reinterpret_cast<uint32_t*>(target + 3 * targetStep), sum, 3);
    }
};

// Adds the light of a lamp to the colours of a mesh (mesh, light, colours).
template<Lamp Kind> void shine(CPU& cpu)
{
    const reg32 *mesh = at<reg32>(arg(cpu, 1)), *light = at<reg32>(arg(cpu, 2)), *out = at<reg32>(arg(cpu, 3));
    const Shine<Kind> four(at<float>(arg(cpu, 2)), mesh[7]);
    const uint8_t *position = at<uint8_t>(mesh[3]), *normal = at<uint8_t>(mesh[5]), *shade = light[14] ? at<uint8_t>(light[14]) : nullptr;
    const uint32_t step = mesh[4], normalStep = mesh[6], shadeStep = light[15], targetStep = out[2];
    uint8_t* target = at<uint8_t>(out[1]);
    int count = int(mesh[0]);
    for (; count >= 4; count -= 4)
    {
        four(position, step, normal, normalStep, shade, shadeStep, target, targetStep);
        position += 4 * step, normal += 4 * normalStep, target += 4 * targetStep;
        if (shade)
            shade += 4 * shadeStep;
    }
    if (count > 0)
    {
        float positions[12];
        uint32_t normals[4], shades[4], colours[4];
        for (int k = 0; k < 4; ++k)                     // the last one again in the places that are left
        {
            const int i = std::min(k, count - 1);
            memcpy(positions + 3 * k, position + i * step, 12);
            memcpy(normals + k, normal + i * normalStep, 4);
            memcpy(colours + k, target + i * targetStep, 4);
            if (shade)
                memcpy(shades + k, shade + i * shadeStep, 4);
        }
        four(reinterpret_cast<uint8_t*>(positions), 12, reinterpret_cast<uint8_t*>(normals), 4, shade ? reinterpret_cast<uint8_t*>(shades) : nullptr, 4,
             reinterpret_cast<uint8_t*>(colours), 4);
        for (int k = 0; k < count; ++k)
            memcpy(target + k * targetStep, colours + k, 4);
    }
    ret(cpu, 1);
}

// 0x46a310: the light of the surroundings plus the main light, darker or brighter by the zones of the track.
struct Daylight
{
    uint32_t        ambient, own, count;
    const uint8_t*  normals;
    uint32_t        step;
    const uint8_t*  zones;                      // or none
    uint32_t        zoneStep, direction, light;
    uint16_t        strength[4];
};

void daylight(const Daylight& l, uint32_t* out)
{
    const uint16x4_t a = wide(l.ambient);
    uint16x4_t c = vshr_n_u16(vmul_u16(wide(l.own), vld1_u16(l.strength)), 4);
    c = vadd_u16(vshr_n_u16(vmul_u16(c, wide(l.light)), 7), vdup_n_u16(1));
    const uint16x8_t ambient = vcombine_u16(a, a), colour = vcombine_u16(c, c), unit = vdupq_n_u16(1);
    const uint8x8_t direction = vreinterpret_u8_u32(vdup_n_u32(l.direction & 0xffffff));
    const uint8x8_t spread0 = vcreate_u8(l.zones ? 0x0302010001000100ull : 0x0100010001000100ull);
    const uint8x8_t spread1 = vcreate_u8(l.zones ? 0x0706050405040504ull : 0x0504050405040504ull);
    const uint8_t *normal = l.normals, *zone = l.zones;
    const auto two = [&](uint32x2_t n, uint32x2_t z) {
        uint16x8_t v = angles(direction, vreinterpret_u8_u32(n), spread0, spread1);
        v = vaddq_u16(shiftSigned(vmulq_u16(shiftSigned(v), colour)), ambient);
        if (zone)
            v = vshrq_n_u16(vmulq_u16(v, vaddw_u8(unit, vreinterpret_u8_u32(z))), 7);
        return vreinterpret_u32_u8(pack(v));
    };
    uint32_t i = 0;
    uint32x2_t z = vdup_n_u32(0);
    for (; i + 2 <= l.count; i += 2, normal += 2 * l.step)
    {
        uint32x2_t n = vld1_dup_u32(reinterpret_cast<const uint32_t*>(normal));
        n = vld1_lane_u32(reinterpret_cast<const uint32_t*>(normal + l.step), n, 1);
        if (zone)
        {
            z = vld1_dup_u32(reinterpret_cast<const uint32_t*>(zone));
            z = vld1_lane_u32(reinterpret_cast<const uint32_t*>(zone + l.zoneStep), z, 1);
            zone += 2 * l.zoneStep;
        }
        vst1_u32(out + i, two(n, z));
    }
    if (i < l.count)
    {
        if (zone)
            z = vld1_dup_u32(reinterpret_cast<const uint32_t*>(zone));
        vst1_lane_u32(out + i, two(vld1_dup_u32(reinterpret_cast<const uint32_t*>(normal)), z), 0);
    }
}

inline uint32_t half(uint32_t colour)           { return colour >> 1 & 0x7f7f7f7f; }

inline uint32_t product(uint32_t a, uint32_t b)         // 0x4717d0
{
    const uint16x4_t v = vshr_n_u16(vmul_u16(vadd_u16(wide(a), vld1_u16(at<uint16_t>(0x4c59d8))), wide(b)), 8);
    return vget_lane_u32(vreinterpret_u32_u8(pack(vcombine_u16(v, v))), 0);
}

}

void sub_46a010(App*, CPU& cpu)                 { shine<Round>(cpu); }
void sub_4699a0(App*, CPU& cpu)                 { shine<Cone>(cpu); }
void sub_469cb0(App*, CPU& cpu)                 { shine<SoftCone>(cpu); }

// The colours of a draw (colours of the material, mesh).
void sub_460470(App* app, CPU& cpu)
{
    if (!s_lamps.read())
        return sub_460470_guest(app, cpu);
    const reg32 material = arg(cpu, 1), mesh = arg(cpu, 2), entry = cpu.esp;
    const reg32* m = at<reg32>(mesh);
    const uint32_t count = m[7];
    cpu.esp -= 0x100;                                   // its variables, on the game's stack
    const reg32 frame = cpu.esp, surface = frame, colours = frame + 0x20, more = frame + 0x2c, alphas = frame + 0x38, faded = frame + 0x44,
                direction = frame + 0x50, zones = frame + 0x5c, inverse = m[2] ? m[2] : frame + 0x60, target = frame + 0x90;
    const auto set = [](reg32 address, std::initializer_list<reg32> values) { std::copy(values.begin(), values.end(), at<reg32>(address)); };
    set(surface, { count, m[1], inverse, m[8], m[9], m[10] + 0xc, m[11], word(material + 8) });
    if (!m[2])
    {
        if (m[1])
            call(app, cpu, sub_46ce30, { m[1], inverse });
        else
            set(inverse, { 0x3f800000, 0, 0, 0, 0x3f800000, 0, 0, 0, 0x3f800000, 0, 0, 0 });
    }
    set(colours, { count, m[12], m[13] });
    const float* sphere = at<float>(m[3]);
    const reg32* kind = at<reg32>(m[5]);
    if (kind[1] == 4 || (kind[1] == 2 && !kind[2]) || (kind[1] == 3 && !((kind[3] - 1) & kind[2])))       // not lit yet this time
    {
        const uint32_t ambient = product(word(material + 4), word(AmbientLight));
        const reg32 main = word(MainLight);
        if (main)
        {
            const float *axis = at<float>(main + 0x30), *d = at<float>(direction);
            for (int i = 0; i < 3; ++i)
                *at<float>(direction + 4 * i) = -axis[i];
            call(app, cpu, sub_46d4d0, { direction, direction });
            call(app, cpu, sub_46bd20, { direction, inverse });
            call(app, cpu, sub_46d4d0, { direction, direction });
            const auto byte = [](float f) { return uint8_t(std::max(-127, std::min(127, int((f - 0.00781f) * 128.0f)))); };         // 0x45faf0
            const reg32* s = at<reg32>(settings(main));
            const uint16_t strength = uint16_t(int32_t(*at<float>(settings(main) + 0x10) * 16.0f));
            const bool inZones = call(app, cpu, sub_460960, { main, mesh, zones }) == 1;
            const Daylight light = { half(ambient), half(word(material + 8)), count, at<uint8_t>(m[10] + 0xc), m[11],
                                     word(zones) ? at<uint8_t>(word(zones)) : nullptr, inZones ? 4u : 0u,
                                     uint32_t(byte(d[0])) | byte(d[1]) << 8 | byte(d[2]) << 16, half(s[5]), { strength, strength, strength, 0 } };
            daylight(light, at<uint32_t>(m[12]));
        }
        else
            for (uint32_t i = 0; i < count; ++i)
                *at<uint32_t>(m[12] + i * m[13]) = half(ambient) & 0xffffff;
        s_lamps.findStill(sphere);
        for (int i = 0; i < s_lamps.still; i += 4)
        {
            uint32_t four;
            memcpy(&four, s_lamps.near + i, 4);
            for (int k = i; four; ++k, four >>= 8)
            {
                if (!(four & 1) || k >= s_lamps.still)
                    continue;
                const reg32 lamp = s_lamps.stillOnes[k];
                if (lamp != main && (test(lamp) == SphereTest || callAddress(app, cpu, test(lamp), { lamp, m[3] }) == 1))
                    call(app, cpu, sub_460a90, { lamp, mesh, surface, colours });
            }
        }
    }
    const uint32_t* result = at<uint32_t>(m[12]);
    bool lit = false;
    for (int i = 0; i < s_lamps.moving; ++i)
    {
        const reg32 lamp = s_lamps.movingOnes[i];
        if (!on(lamp) || !(test(lamp) == SphereTest ? touches(lamp, sphere) : callAddress(app, cpu, test(lamp), { lamp, m[3] }) == 1))
            continue;
        if (!lit)
        {
            set(more, { count, call(app, cpu, sub_460d50, { count }), 4 });
            memset(at<uint8_t>(word(more + 4)), 0, 4 * count);
        }
        lit = true;
        call(app, cpu, sub_460a90, { lamp, mesh, surface, more });
    }
    if (lit)                                            // 0x471810
    {
        uint32_t* sum = at<uint32_t>(word(more + 4));
        const uint8_t* own = at<uint8_t>(m[12]);
        result = sum;
        for (uint32_t i = 0; i < count; ++i, own += m[13])
            sum[i] = vget_lane_u32(vreinterpret_u32_u8(vqadd_u8(vreinterpret_u8_u32(vld1_dup_u32(reinterpret_cast<const uint32_t*>(own))),
                                                               vreinterpret_u8_u32(vdup_n_u32(sum[i])))), 0);
    }
    const uint32_t alpha = uint32_t(int32_t(*at<float>(m[4] + 0x10) * 255.0f));
    splitColours(count, result, at<uint8_t>(m[14]), m[15], true, m[16] ? nullptr : &alpha);
    if (m[16])                                          // an alpha for each vertex: four of them in a word
    {
        const reg32 words = (count + 3) >> 2;
        set(alphas, { words, m[16], 4 });
        set(faded, { words, call(app, cpu, sub_460d50, { words }), 4 });
        set(target, { count, m[14], m[15] });
        call(app, cpu, sub_471890, { alphas, alpha | alpha << 8 | alpha << 16 | alpha << 24, faded });
        call(app, cpu, sub_46a5b0, { target, faded });
    }
    cpu.esp = entry;
    ret(cpu, 1);
}

}

}
