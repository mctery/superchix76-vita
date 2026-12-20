// The functions of the game that transform, clip and hand over vertices, written natively (NEON). They take the place of the
// translated ones (NATIVE_OVERRIDES in generate_sc76.py), which do the same one vertex and one x87 instruction at a time and
// took half of the time of a picture. The order of every calculation is the original's, so the results are the same bit for bit;
// ../scripts/compare.py on two records of a race (record.cpp) shows whether that is still so.
#include "did3d.h"
#include "guestcode.h"
#include "neon.h"

#include <native.h>

#include <algorithm>
#include <cmath>

bool rc::g_translated;

namespace sc76
{

void sub_458c90_guest(App* app, CPU& cpu);
void sub_4590d0_guest(App* app, CPU& cpu);
void sub_4086f0(App* app, CPU& cpu);
void sub_459970(App* app, CPU& cpu);

namespace native
{

namespace
{

typedef did3d::Vertex Vertex;

struct View                             // 0x4e4308; the pointer at 0x4f13d8 leads there
{
    reg32       unknown;
    float       left, top, right, bottom;
    float       scaleX, scaleY, near, far, depthScale, depth;       // x = X / Z * scaleX + left, z = depthScale / Z + depth
    reg32       fog;
    float       fogStart, fogEnd, fogScale;
    reg32       fogTable[1024];         // fog factor << 24, by (Z - near) * fogScale
    reg32       fogCallback;
};
static_assert(offsetof(View, fogTable) == 0x3c && offsetof(View, fogCallback) == 0x103c, "View");
const reg32 ViewAddress = 0x4e4308;

struct Clip                             // a vertex that may have to be clipped
{
    float       x, y, z;                // on the screen
    uint32_t    diffuse, specular;
    float       rhw, uv[2][2];
    float       X, Y, Z;                // in front of the camera; visible: 0 <= X <= Z, 0 <= Y <= Z, near <= Z <= far
    uint32_t    code;                   // bits of the conditions that do not hold: X, Z - X, Y, Z - Y, Z - near, far - Z
};
static_assert(sizeof(Clip) == 0x38 && sizeof(Vertex) == 40, "Clip");

const uint32_t Stride = sizeof(Vertex);

inline uint32_t bits(float f)           { uint32_t u; memcpy(&u, &f, 4); return u; }
inline uint32_t negative(float f)       { return bits(f) >> 31; }

// ---- Transforming ---------------------------------------------------------------------------------------------------

// The numbers of a transformation, in the registers the code below expects them in.
struct Transform
{
    float32x4_t a, b, c;                // matrix: rows of three, axes and origin
    float32x4_t scales, offsets;        // x, y, depth, fog; left, top, depth, near
    float32x4_t ends;                   // 1, end of the fog, far
    Transform(const float* m, const View& v)
        : a(vld1q_f32(m)), b(vld1q_f32(m + 4)), c(vld1q_f32(m + 8)), scales{ v.scaleX, v.scaleY, v.depthScale, v.fogScale },
          offsets{ v.left, v.top, v.depth, v.near }, ends{ 1.0f, v.fogEnd, v.far, 0.0f } {}
};

#define TRANSFORM_REGISTERS(t)                              \
    register float32x4_t q0 asm("q0") = (t).a;              \
    register float32x4_t q1 asm("q1") = (t).b;              \
    register float32x4_t q2 asm("q2") = (t).c;              \
    register float32x4_t q3 asm("q3") = (t).scales;         \
    register float32x4_t q4 asm("q4") = (t).offsets;        \
    register float32x4_t q7 asm("q7") = (t).ends;           \
    register float32x4_t q5 asm("q5");                      \
    register float32x4_t q11 asm("q11");                    \
    register float32x4_t q12 asm("q12")

// Four positions (q8 to q10) to X (q11), Y (q12), Z (q5) in front of the camera: ((x * m0 + y * m3) + z * m6) + m9 and so on.
#define TRANSFORM                                           \
    "vld3.32   {d16, d18, d20}, [%[in]]!\n\t"               \
    "vld3.32   {d17, d19, d21}, [%[in]]!\n\t"               \
    "vmul.f32  q11, q8, d0[0]\n\t"                          \
    "vmul.f32  q12, q8, d0[1]\n\t"                          \
    "vmul.f32  q13, q8, d1[0]\n\t"                          \
    "vdup.32   q14, d4[1]\n\t"                              \
    "vmla.f32  q11, q9, d1[1]\n\t"                          \
    "vmla.f32  q12, q9, d2[0]\n\t"                          \
    "vmla.f32  q13, q9, d2[1]\n\t"                          \
    "vdup.32   q15, d5[0]\n\t"                              \
    "vmla.f32  q11, q10, d3[0]\n\t"                         \
    "vmla.f32  q12, q10, d3[1]\n\t"                         \
    "vmla.f32  q13, q10, d4[0]\n\t"                         \
    "vdup.32   q10, d5[1]\n\t"                              \
    "vadd.f32  q11, q11, q14\n\t"                           \
    "vadd.f32  q12, q12, q15\n\t"                           \
    "vadd.f32  q5, q13, q10\n\t"

// To the screen: 1 / Z (q6) with the exact divider, x (q8), y (q9), depth (q10).
#define PROJECT                                             \
    "vdiv.f32  s24, s28, s20\n\t"                           \
    "vdup.32   q8, d8[0]\n\t"                               \
    "vdiv.f32  s25, s28, s21\n\t"                           \
    "vdup.32   q9, d8[1]\n\t"                               \
    "vdiv.f32  s26, s28, s22\n\t"                           \
    "vdup.32   q10, d9[0]\n\t"                              \
    "vmul.f32  q13, q11, d6[0]\n\t"                         \
    "vdiv.f32  s27, s28, s23\n\t"                           \
    "vmul.f32  q14, q12, d6[1]\n\t"                         \
    "vmla.f32  q10, q6, d7[0]\n\t"                          \
    "vmla.f32  q8, q13, q6\n\t"                             \
    "vmla.f32  q9, q14, q6\n\t"

// Places in the fog table (q9): (Z - near) * scale, the last one from the end of the fog on.
#define FOG                                                 \
    "vdup.32   q8, d9[1]\n\t"                               \
    "vdup.32   q9, d14[1]\n\t"                              \
    "vsub.f32  q8, q5, q8\n\t"                              \
    "vcgt.f32  q9, q9, q5\n\t"                              \
    "vmul.f32  q8, q8, d7[1]\n\t"                           \
    "vmov.i32  q10, #0x3ff\n\t"                             \
    "vcvt.s32.f32 q8, q8\n\t"                               \
    "vbsl      q9, q8, q10\n\t"                             \
    "vmov      %[p0], %[p1], d18\n\t"                       \
    "vmov      %[p2], %[p3], d19\n\t"

inline void setFog(uint32_t* specular, const reg32* table, uint32_t place) { *specular = (*specular & 0xffffff) | table[int32_t(place)]; }

// Patches of fog on the ground (0x4081f0) are a callback that only acts on some tracks.
bool fogCallback(const View& view)
{
    if (!view.fog || !view.fogCallback)
        return false;
    if (view.fogCallback != 0x4081f0)
        return true;
    if (!word(0x4b8f94))
        return false;
    *at<reg32>(0x4da1b0) = 1;
    return !word(0x4b8f90);
}

void copyTexture(const float* in, uint32_t count, uint8_t* out, uint32_t stride)
{
    for (; count; --count, in += 2, out += stride)
        vst1_f32(reinterpret_cast<float*>(out), vld1_f32(in));
}

// Four visible vertices.
inline __attribute__((always_inline)) float32x4_t drawFour(const Transform& t, const float* in, Vertex* out, const reg32* fogTable)
{
    TRANSFORM_REGISTERS(t);
    uint8_t* p = reinterpret_cast<uint8_t*>(out);
    asm volatile(
        "pld       [%[in], #128]\n\t"
        TRANSFORM
        PROJECT
        "vmov      q11, q6\n\t"
        "vst4.32   {d16[0], d18[0], d20[0], d22[0]}, [%[p]], %[stride]\n\t"
        "vst4.32   {d16[1], d18[1], d20[1], d22[1]}, [%[p]], %[stride]\n\t"
        "vst4.32   {d17[0], d19[0], d21[0], d23[0]}, [%[p]], %[stride]\n\t"
        "vst4.32   {d17[1], d19[1], d21[1], d23[1]}, [%[p]], %[stride]\n\t"
        : [in] "+r"(in), [p] "+r"(p), "=w"(q5), "=w"(q11), "=w"(q12)
        : "w"(q0), "w"(q1), "w"(q2), "w"(q3), "w"(q4), "w"(q7), [stride] "r"(Stride)
        : "q6", "q8", "q9", "q10", "q13", "q14", "q15", "memory");
    if (fogTable)
    {
        uint32_t p0, p1, p2, p3;
        asm(FOG : [p0] "=&r"(p0), [p1] "=&r"(p1), [p2] "=&r"(p2), [p3] "=&r"(p3) : "w"(q3), "w"(q4), "w"(q5), "w"(q7) : "q8", "q9", "q10");
        setFog(&out[0].specular, fogTable, p0);
        setFog(&out[1].specular, fogTable, p1);
        setFog(&out[2].specular, fogTable, p2);
        setFog(&out[3].specular, fogTable, p3);
    }
    else
        for (int k = 0; k < 4; ++k)
            out[k].specular |= 0xff000000;
    return q5;
}

}

// Transform (stream of a draw, request): vertices that are all visible go straight into the draw. Request: count, positions,
// specular colours and their stride, texture coordinate sets and their addresses, 6 bounds wanted, matrix, 8 bounds.
void sub_458c90(App* app, CPU& cpu)
{
    const reg32 *stream = at<reg32>(arg(cpu, 1)), *p = at<reg32>(arg(cpu, 2));
    if (stream[3] != Stride || stream[5] != Stride || stream[4] != stream[2] + offsetof(Vertex, rhw) || p[3] != Stride
        || p[2] != stream[2] + offsetof(Vertex, specular) || p[4] > 2 || int(p[0]) <= 0)
        return sub_458c90_guest(app, cpu);
    const View& view = *at<View>(ViewAddress);
    const uint32_t count = p[0];
    const bool callback = fogCallback(view);
    const reg32 depths = callback ? call(app, cpu, sub_459970, { count }) : 0;
    const reg32* const fog = view.fog ? view.fogTable : nullptr;
    const Transform transform(at<float>(p[7]), view);
    const float* in = at<float>(p[1]);
    Vertex* const out = at<Vertex>(stream[2]);
    uint32_t i = 0;
    for (; i + 4 <= count; i += 4)
    {
        const float32x4_t Z = drawFour(transform, in + 3 * i, out + i, fog);
        if (callback)
            vst1q_f32(at<float>(depths) + i, Z);
    }
    if (const uint32_t rest = count - i)
    {
        float positions[12], Z[4];
        Vertex v[4];
        for (uint32_t k = 0; k < 4; ++k)                // the last ones again in the places that are left
        {
            memcpy(positions + 3 * k, in + 3 * (i + std::min(k, rest - 1)), 12);
            v[k].specular = out[i + std::min(k, rest - 1)].specular;
        }
        vst1q_f32(Z, drawFour(transform, positions, v, fog));
        for (uint32_t k = 0; k < rest; ++k)
        {
            vst1q_f32(&out[i + k].x, vld1q_f32(&v[k].x));
            out[i + k].specular = v[k].specular;
            if (callback)
                at<float>(depths)[i + k] = Z[k];
        }
    }
    *at<reg32>(p[8]) = 0;                           // no bounds: the renderer does not use them
    for (uint32_t k = 0; k < p[4]; ++k)
        copyTexture(at<float>(at<reg32>(p[5])[k]), count, at<uint8_t>(stream[10 + k]), stream[12 + k]);
    if (callback)
    {
        const reg32 base = cpu.esp;
        cpu.esp -= 9 * 4;
        const reg32 words[9] = { count, 0, 0, stream[2], stream[3], depths, 4, p[2], p[3] }, block = cpu.esp;
        memcpy(at<reg32>(block), words, sizeof(words));
        callAddress(app, cpu, view.fogCallback, { block });
        cpu.esp = base;
    }
    ret(cpu);
}

namespace
{

// Four vertices that may have to be clipped: the place in space and which planes cut them off, and for visible ones the rest.
inline __attribute__((always_inline)) void clipFour(const Transform& t, const float* in, Clip* out, uint8_t* specular, uint32_t stride, const reg32* fogTable, uint32_t mask)
{
    TRANSFORM_REGISTERS(t);
    uint8_t *p = reinterpret_cast<uint8_t*>(&out->X), *s = reinterpret_cast<uint8_t*>(out), *w = reinterpret_cast<uint8_t*>(&out->rhw);
    uint32_t c0, c1, c2, c3;
    asm volatile(
        "pld       [%[in], #128]\n\t"
        TRANSFORM
        "vsub.f32  q8, q5, q11\n\t"                     // Z - X
        "vsub.f32  q9, q5, q12\n\t"                     // Z - Y
        "vmov      q10, q12\n\t"
        "vdup.32   q15, d9[1]\n\t"                      // near
        "vmov      q13, q5\n\t"
        "vdup.32   q14, d15[0]\n\t"                     // far
        "vsub.f32  q15, q5, q15\n\t"
        "vsub.f32  q14, q14, q5\n\t"
        "vsri.32   q8, q11, #1\n\t"                     // the signs of X, Z - X, Y, Z - Y, Z - near, far - Z
        "vsri.32   q10, q8, #1\n\t"
        "vdup.32   q8, %[mask]\n\t"
        "vsri.32   q9, q10, #1\n\t"
        "vsri.32   q15, q9, #1\n\t"
        "vsri.32   q14, q15, #1\n\t"
        "vshr.u32  q14, q14, #26\n\t"
        "vand      q14, q14, q8\n\t"
        "vst4.32   {d22[0], d24[0], d26[0], d28[0]}, [%[p]], %[size]\n\t"
        "vst4.32   {d22[1], d24[1], d26[1], d28[1]}, [%[p]], %[size]\n\t"
        "vst4.32   {d23[0], d25[0], d27[0], d29[0]}, [%[p]], %[size]\n\t"
        "vst4.32   {d23[1], d25[1], d27[1], d29[1]}, [%[p]], %[size]\n\t"
        "vmov      %[c0], %[c1], d28\n\t"
        "vmov      %[c2], %[c3], d29\n\t"
        : [in] "+r"(in), [p] "+r"(p), "=w"(q5), "=w"(q11), "=w"(q12), [c0] "=&r"(c0), [c1] "=&r"(c1), [c2] "=&r"(c2), [c3] "=&r"(c3)
        : "w"(q0), "w"(q1), "w"(q2), "w"(q3), "w"(q4), "w"(q7), [size] "r"(sizeof(Clip)), [mask] "r"(mask)
        : "q8", "q9", "q10", "q13", "q14", "q15", "memory");
    if (c0 && c1 && c2 && c3)
        return;
    asm volatile(
        PROJECT
        "vst3.32   {d16[0], d18[0], d20[0]}, [%[s]], %[size]\n\t"
        "vst1.32   {d12[0]}, [%[w]], %[size]\n\t"
        "vst3.32   {d16[1], d18[1], d20[1]}, [%[s]], %[size]\n\t"
        "vst1.32   {d12[1]}, [%[w]], %[size]\n\t"
        "vst3.32   {d17[0], d19[0], d21[0]}, [%[s]], %[size]\n\t"
        "vst1.32   {d13[0]}, [%[w]], %[size]\n\t"
        "vst3.32   {d17[1], d19[1], d21[1]}, [%[s]], %[size]\n\t"
        "vst1.32   {d13[1]}, [%[w]], %[size]\n\t"
        : [s] "+r"(s), [w] "+r"(w)
        : "w"(q3), "w"(q4), "w"(q5), "w"(q7), "w"(q11), "w"(q12), [size] "r"(sizeof(Clip))
        : "q6", "q8", "q9", "q10", "q13", "q14", "memory");
    const auto colour = [&](uint32_t k) { return reinterpret_cast<uint32_t*>(specular + k * stride); };
    if (fogTable)
    {
        uint32_t p0, p1, p2, p3;
        asm(FOG : [p0] "=&r"(p0), [p1] "=&r"(p1), [p2] "=&r"(p2), [p3] "=&r"(p3) : "w"(q3), "w"(q4), "w"(q5), "w"(q7) : "q8", "q9", "q10");
        if (!c0) setFog(colour(0), fogTable, p0);
        if (!c1) setFog(colour(1), fogTable, p1);
        if (!c2) setFog(colour(2), fogTable, p2);
        if (!c3) setFog(colour(3), fogTable, p3);
    }
    else
    {
        if (!c0) *colour(0) |= 0xff000000;
        if (!c1) *colour(1) |= 0xff000000;
        if (!c2) *colour(2) |= 0xff000000;
        if (!c3) *colour(3) |= 0xff000000;
    }
}

}

// Transform (clip vertices, request): vertices that may have to be clipped.
void sub_4590d0(App* app, CPU& cpu)
{
    const reg32 clipAddress = arg(cpu, 1), *p = at<reg32>(arg(cpu, 2));
    const int count = int(p[0]);
    if (p[4] > 2 || count <= 0)
        return sub_4590d0_guest(app, cpu);
    const View& view = *at<View>(ViewAddress);
    const reg32* const fog = view.fog ? view.fogTable : nullptr;
    const reg32 State = word(0x4e53d4);
    const uint32_t mask = word(State + 0x154) == 2 && word(State + 0x16c) == 1 ? 0x1f : 0x3f;       // no far plane
    const Transform transform(at<float>(p[7]), view);
    const float* in = at<float>(p[1]);
    Clip* const out = at<Clip>(clipAddress);
    uint8_t* const specular = at<uint8_t>(p[2]);
    const uint32_t stride = p[3];
    int i = 0;
    for (; i + 4 <= count; i += 4)
        clipFour(transform, in + 3 * i, out + i, specular + i * stride, stride, fog, mask);
    if (const int rest = count - i)
    {
        float positions[12];
        Clip v[4];
        uint32_t colours[4];
        for (int k = 0; k < 4; ++k)                     // the last ones again in the places that are left
        {
            memcpy(positions + 3 * k, in + 3 * (i + std::min(k, rest - 1)), 12);
            memcpy(&colours[k], specular + (i + std::min(k, rest - 1)) * stride, 4);
        }
        clipFour(transform, positions, v, reinterpret_cast<uint8_t*>(colours), 4, fog, mask);
        for (int k = 0; k < rest; ++k)
        {
            Clip& c = out[i + k];
            c.x = v[k].x, c.y = v[k].y, c.z = v[k].z, c.rhw = v[k].rhw;
            vst1q_f32(&c.X, vld1q_f32(&v[k].X));
            memcpy(specular + (i + k) * stride, &colours[k], 4);
        }
    }
    for (uint32_t k = 0; k < p[4]; ++k)
        copyTexture(at<float>(at<reg32>(p[5])[k]), count, at<uint8_t>(clipAddress + offsetof(Clip, uv) + 8 * k), sizeof(Clip));
    if (fogCallback(view))
    {
        const reg32 base = cpu.esp;
        cpu.esp -= 9 * 4;
        const reg32 size = sizeof(Clip), block = cpu.esp;
        const reg32 words[9] = { reg32(count), clipAddress + reg32(offsetof(Clip, code)), size, clipAddress, size, clipAddress + reg32(offsetof(Clip, Z)), size,
                                 p[2], p[3] };
        memcpy(at<reg32>(block), words, sizeof(words));
        callAddress(app, cpu, view.fogCallback, { block });
        cpu.esp = base;
    }
    ret(cpu);
}

// ---- Clipping -------------------------------------------------------------------------------------------------------

namespace
{

// The vertex a share t of the way from a to b: texture coordinates and colours. A diffuse colour of 255 goes on in the specular
// one, so both are one value from 0 to 511 here (halved, as the original does it).
void between(Clip& out, float t, const Clip& a, const Clip& b)
{
    const float32x4_t ua = vld1q_f32(a.uv[0]), ub = vld1q_f32(b.uv[0]);
    vst1q_f32(out.uv[0], vmlaq_n_f32(ua, vsubq_f32(ub, ua), t));
    const int32_t share = int32_t(t * 256.0f);
    const uint16x8_t full = vdupq_n_u16(0xff), more = vdupq_n_u16(0x100);
    const uint32x2_t da = vld1_u32(&a.diffuse), db = vld1_u32(&b.diffuse);
    const uint16x8_t wa = vmovl_u8(vreinterpret_u8_u32(da)), wb = vmovl_u8(vreinterpret_u8_u32(db));        // diffuse, specular
    const uint16x4_t a0 = vget_low_u16(wa), b0 = vget_low_u16(wb), f = vget_low_u16(full), m = vget_low_u16(more);
    const uint16x4_t va = vshr_n_u16(vbsl_u16(vceq_u16(a0, f), vadd_u16(vget_high_u16(wa), m), a0), 1);
    const uint16x4_t vb = vshr_n_u16(vbsl_u16(vceq_u16(b0, f), vadd_u16(vget_high_u16(wb), m), b0), 1);
    const int32x4_t product = vmull_s16(vreinterpret_s16_u16(vsub_u16(vb, va)), vdup_n_s16(int16_t(share)));
    uint16x4_t sum = vadd_u16(vreinterpret_u16_s16(vshrn_n_s32(product, 8)), va);
    sum = vshl_n_u16(vset_lane_u16(0, sum, 3), 1);
    const uint32x2_t colours = vreinterpret_u32_u8(vqmovun_s16(vreinterpretq_s16_u16(vcombine_u16(sum, vqsub_u16(sum, m)))));
    const int32_t aa = int32_t(a.diffuse) >> 24, as = int32_t(a.specular) >> 24;
    const uint32_t alpha = ((uint32_t(((int32_t(b.diffuse) >> 24) - aa) * share) >> 8) + aa) << 24;
    const uint32_t alphaSpecular = ((uint32_t(((int32_t(b.specular) >> 24) - as) * share) >> 8) + as) << 24;
    out.diffuse = vget_lane_u32(colours, 0) | alpha;
    out.specular = vget_lane_u32(colours, 1) | alphaSpecular;
}

struct Polygon
{
    enum { Near = 0x10, Far = 0x20, Top = 4, Bottom = 8, Left = 1, Right = 2 };
    const Clip*     corners[2][16];
    const Clip**    list;
    uint32_t        count;
    Clip            fresh[16];
    uint32_t        freshCount;

    // Walks around the polygon and keeps the corners inside of a plane; cut makes the new corner on an edge that crosses it.
    template<class Cut> bool clip(uint32_t plane, Cut cut)
    {
        const Clip** out = list == corners[0] ? corners[1] : corners[0];
        uint32_t n = 0;
        const Clip* a = list[count - 1];
        for (uint32_t i = 0; i < count; ++i)
        {
            const Clip* b = list[i];
            if (!(a->code & plane))
                out[n++] = a;
            if ((a->code ^ b->code) & plane)
            {
                Clip& c = fresh[freshCount++];
                between(c, cut(c, *a, *b), *a, *b);
                out[n++] = &c;
            }
            a = b;
        }
        list = out;
        count = n;
        return n >= 3;
    }

    uint32_t codes() const
    {
        uint32_t any = 0;
        for (uint32_t i = 0; i < count; ++i)
            any |= list[i]->code;
        return any;
    }
};

inline float mix(float a, float b, float t)     { return (b - a) * t + a; }

template<int Plane> inline float cutDepth(Clip& c, const Clip& a, const Clip& b, float depth)
{
    const float t = (depth - a.Z) / (b.Z - a.Z);
    c.X = mix(a.X, b.X, t);
    c.Y = mix(a.Y, b.Y, t);
    c.Z = depth;
    c.code = Plane | negative(c.X) | negative(c.Z - c.X) << 1 | negative(c.Y) << 2 | negative(c.Z - c.Y) << 3;
    return t;
}

// Clips a triangle (codes: or of its corners). False when nothing is left.
bool clipTriangle(Polygon& p, const Clip& a, const Clip& b, const Clip& c, uint32_t codes, const View& view)
{
    p.list = p.corners[0];
    p.list[0] = &a, p.list[1] = &b, p.list[2] = &c;
    p.count = 3;
    p.freshCount = 0;
    if (codes & (Polygon::Near | Polygon::Far))
    {
        if (codes & Polygon::Near && !p.clip(Polygon::Near, [&](Clip& n, const Clip& a, const Clip& b) { return cutDepth<Polygon::Near>(n, a, b, view.near); }))
            return false;
        if (codes & Polygon::Far && !p.clip(Polygon::Far, [&](Clip& n, const Clip& a, const Clip& b) { return cutDepth<Polygon::Far>(n, a, b, view.far); }))
            return false;
        codes = p.codes();
    }
    if (codes & (Polygon::Top | Polygon::Bottom))
    {
        if (codes & Polygon::Top && !p.clip(Polygon::Top, [](Clip& n, const Clip& a, const Clip& b) {
                const float t = a.Y / (a.Y - b.Y);
                n.X = mix(a.X, b.X, t);
                n.Y = 0.0f;
                n.Z = mix(a.Z, b.Z, t);
                n.code = (a.code & 0xfffffff4) | Polygon::Top | negative(n.X) | negative(n.Z - n.X) << 1;
                return t;
            }))
            return false;
        if (codes & Polygon::Bottom && !p.clip(Polygon::Bottom, [](Clip& n, const Clip& a, const Clip& b) {
                const float d = a.Y - a.Z, t = d / ((b.Z - b.Y) + d);
                n.X = mix(a.X, b.X, t);
                n.Y = n.Z = mix(a.Z, b.Z, t);
                n.code = (a.code & 0xfffffff8) | Polygon::Bottom | negative(n.X) | negative(n.Z - n.X) << 1;
                return t;
            }))
            return false;
        codes = p.codes();
    }
    if (codes & (Polygon::Left | Polygon::Right))
    {
        if (codes & Polygon::Left && !p.clip(Polygon::Left, [](Clip& n, const Clip& a, const Clip& b) {
                const float t = a.X / (a.X - b.X);
                n.X = 0.0f;
                n.Y = mix(a.Y, b.Y, t);
                n.Z = mix(a.Z, b.Z, t);
                n.code = (a.code & 0xfffffffd) | Polygon::Left;
                return t;
            }))
            return false;
        if (codes & Polygon::Right && !p.clip(Polygon::Right, [](Clip& n, const Clip& a, const Clip& b) {
                const float d = a.X - a.Z, t = d / ((b.Z - b.X) + d);
                n.Y = mix(a.Y, b.Y, t);
                n.X = n.Z = mix(a.Z, b.Z, t);
                n.code = (a.code & 0xfffffffe) | Polygon::Right;
                return t;
            }))
            return false;
    }
    return true;
}

// The place on the screen and the fog of a corner made by clipping.
void finish(App* app, CPU& cpu, Clip& v, const View& view, bool callback)
{
    const uint32_t code = v.code & 0x3f;
    const float w = 1.0f / v.Z;
    v.rhw = w;
    v.x = (code & 3) == Polygon::Left ? view.left : (code & 3) == Polygon::Right ? view.right : w * view.scaleX * v.X + view.left;
    v.y = (code & 15) == Polygon::Top ? view.top : (code & 15) == Polygon::Bottom ? view.bottom : w * view.scaleY * v.Y + view.top;
    v.z = code == Polygon::Near ? 0.01f : code == Polygon::Far ? 0.99f : w * view.depthScale + view.depth;
    if (!view.fog)
    {
        v.specular |= 0xff000000;
        return;
    }
    setFog(&v.specular, view.fogTable, v.Z < view.fogEnd ? uint32_t(int32_t((v.Z - view.near) * view.fogScale)) : 1023);
    if (callback)
    {
        const reg32 base = cpu.esp, vertex = base - sizeof(Clip), block = vertex - 9 * 4;
        memcpy(at<Clip>(vertex), &v, sizeof(v));
        const reg32 words[9] = { 1, 0, 0, vertex, 0, vertex + reg32(offsetof(Clip, Z)), 0, vertex + reg32(offsetof(Clip, specular)), 0 };
        memcpy(at<reg32>(block), words, sizeof(words));
        cpu.esp = block;
        callAddress(app, cpu, view.fogCallback, { block });
        cpu.esp = base;
        memcpy(&v, at<Clip>(vertex), sizeof(v));
    }
}

inline void put(Vertex& out, const Clip& v)
{
    out.x = v.x, out.y = v.y, out.z = v.z, out.rhw = v.rhw;
    out.diffuse = v.diffuse, out.specular = v.specular;
    vst1q_f32(out.uv[0], vld1q_f32(v.uv[0]));
}

enum Culling { None, Screen, Plane };

// Draw (request): the triangles of a mesh. Request: clip vertices, description of the draw, vertex count, positions, triangle
// count, normals, corners. The original writes three vertices for each triangle; here they are shared.
template<Culling Cull> void drawTriangles(App* app, CPU& cpu)
{
    const reg32* t = at<reg32>(arg(cpu, 1));
    Vertex* vertices;
    uint16_t* indices;
    if (!did3d::beginTriangles(at<reg32>(t[1]), vertices, indices))
        return ret(cpu);
    const View& view = *at<View>(word(0x4f13d8));
    const bool callback = fogCallback(view), front = word(0x4f13a8) == 0;
    const float eye[3] = { *at<float>(0x4f13b0), *at<float>(0x4f13b4), *at<float>(0x4f13b8) };
    const Clip* const clip = at<Clip>(t[0]);
    const float *const positions = at<float>(t[3]), *normal = at<float>(t[5]);
    const uint16_t* corner = at<uint16_t>(t[6]);
    static uint16_t s_places[0x10000];                      // of the mesh's vertices in this draw, plus 1
    memset(s_places, 0, std::min<uint32_t>(t[2], 0x10000) * sizeof(uint16_t));
    uint32_t vertexCount = 0, indexCount = 0;
    const auto place = [&](uint32_t c) {
        uint32_t i = s_places[c];
        if (!i)
        {
            put(vertices[vertexCount], clip[c]);
            s_places[c] = i = uint16_t(++vertexCount);
        }
        return uint16_t(i - 1);
    };
    for (int n = int(t[4]); n > 0; --n, corner += 3, normal += 3)
    {
        const Clip &a = clip[corner[0]], &b = clip[corner[1]], &c = clip[corner[2]];
        const uint32_t any = a.code | b.code | c.code;
        if (a.code & b.code & c.code)
            continue;
        if (Cull == Screen)
        {
            const float det = (c.X * b.Y - b.X * c.Y) * a.Z + (b.X * c.Z - c.X * b.Z) * a.Y + (b.Z * c.Y - b.Y * c.Z) * a.X;
            if (front ? det < 0.0f : det > 0.0f)
                continue;
        }
        else if (Cull == Plane)
        {
            const float* p = positions + 3 * corner[0];
            const float d = (p[2] - eye[2]) * normal[2] + (p[1] - eye[1]) * normal[1] + (p[0] - eye[0]) * normal[0];
            if (int32_t(bits(d)) > 0)
                continue;
        }
        if (vertexCount + 16 > did3d::MaxVertices || indexCount + 48 > did3d::MaxIndices)
            break;
        if (!any)
        {
            indices[indexCount] = place(corner[0]);
            indices[indexCount + 1] = place(corner[1]);
            indices[indexCount + 2] = place(corner[2]);
            indexCount += 3;
            continue;
        }
        cpu.fpu.control.word |= 0xc00;                      // the original leaves the x87 rounding towards zero
        Polygon polygon;
        if (!clipTriangle(polygon, a, b, c, any, view))
            continue;
        uint16_t fan[16] = {};
        for (uint32_t i = 0; i < polygon.count; ++i)
        {
            const Clip* v = polygon.list[i];
            if (v->code & 0x3f)
            {
                finish(app, cpu, const_cast<Clip&>(*v), view, callback);
                put(vertices[vertexCount], *v);
                fan[i] = uint16_t(vertexCount++);
            }
            else
                fan[i] = place(uint32_t(v - clip));
        }
        for (uint32_t k = polygon.count - 1; k >= 2; --k, indexCount += 3)
            indices[indexCount] = fan[0], indices[indexCount + 1] = fan[k - 1], indices[indexCount + 2] = fan[k];
    }
    did3d::endTriangles(vertexCount, indexCount);
    ret(cpu);
}

}

void sub_466d30(App* app, CPU& cpu)     { drawTriangles<None>(app, cpu); }
void sub_4668b0(App* app, CPU& cpu)     { drawTriangles<Screen>(app, cpu); }
void sub_466460(App* app, CPU& cpu)     { drawTriangles<Plane>(app, cpu); }

// 0x4081f0: patches of mist on the track. The screen is divided into cells that know from which depth to which the mist reaches in them;
// each vertex (request: count, then clip codes, places on the screen, depths and specular colours, each an address and a stride) gets
// the fog of the part of its line of sight that lies in the mist.
void sub_4081f0(App*, CPU& cpu)
{
    if (!word(0x4b8f94))
        return ret(cpu);
    *at<reg32>(0x4da1b0) = 1;
    if (word(0x4b8f90))
        return ret(cpu);
    const reg32* r = at<reg32>(arg(cpu, 1));
    const reg32 visible = 0;
    const uint8_t *code = r[1] ? at<uint8_t>(r[1]) : reinterpret_cast<const uint8_t*>(&visible), *place = at<uint8_t>(r[3]), *depth = at<uint8_t>(r[5]);
    uint8_t* colour = at<uint8_t>(r[7]);
    const uint32_t codeStep = r[1] ? r[2] : 0, placeStep = r[4], depthStep = r[6], colourStep = r[8];
    const float32x4_t scale = vcombine_f32(vld1_f32(at<float>(0x4da1b8)), vld1_f32(at<float>(0x4da1b8)));
    const float strength = *at<float>(0x4da1b4);
    const uint8_t* cells = at<uint8_t>(word(0x4da1d8));
    for (int count = int(r[0]); count > 0; count -= 4, code += 4 * codeStep, place += 4 * placeStep, depth += 4 * depthStep, colour += 4 * colourStep)
    {
        const uint32_t last = std::min(count, 4) - 1, one = std::min(1u, last), two = std::min(2u, last), three = std::min(3u, last);
        const auto four = [&](const uint8_t* p, uint32_t step) {
            uint32x4_t v = vdupq_n_u32(0);
            v = vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p), v, 0);
            v = vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p + one * step), v, 1);
            v = vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p + two * step), v, 2);
            return vld1q_lane_u32(reinterpret_cast<const uint32_t*>(p + three * step), v, 3);
        };
        const auto pair = [](const uint8_t* p) { return vld1_f32(reinterpret_cast<const float*>(p)); };
        const uint32x4_t codes = four(code, codeStep), clipped = vtstq_u32(codes, codes);
        const int32x4_t a = vcvtq_s32_f32(vmulq_f32(vcombine_f32(pair(place), pair(place + one * placeStep)), scale));
        const int32x4_t b = vcvtq_s32_f32(vmulq_f32(vcombine_f32(pair(place + two * placeStep), pair(place + three * placeStep)), scale));
        const int32x4x2_t cell = vuzpq_s32(a, b);
        uint32_t offset[4];
        lanes(vbicq_u32(vreinterpretq_u32_s32(vaddq_s32(vshlq_n_s32(cell.val[0], 3), vshlq_n_s32(cell.val[1], 9))), clipped), offset);
        const float32x4x2_t ends = vuzpq_f32(vcombine_f32(pair(cells + offset[0]), pair(cells + offset[1])),
                                             vcombine_f32(pair(cells + offset[2]), pair(cells + offset[3])));
        const float32x4_t near = ends.val[0], far = ends.val[1], z = vreinterpretq_f32_u32(four(depth, depthStep));
        const int32x4_t before = vorrq_s32(vreinterpretq_s32_f32(far), vreinterpretq_s32_f32(vsubq_f32(z, near)));     // a sign: no mist, or behind it
        const uint32x4_t in = vbicq_u32(vcgeq_s32(before, vdupq_n_s32(0)), clipped);
        if (!any(in))
            continue;
        const float32x4_t thickness = vsubq_f32(vminq_f32(far, z), vmaxq_f32(near, vdupq_n_f32(0.0f)));
        const int32x4_t fog = vcvtq_s32_f32(vmulq_n_f32(vmulq_n_f32(thickness, strength), 255.0f));
        uint32x4_t c = four(colour, colourStep);
        const int32x4_t clear = vmaxq_s32(vsubq_s32(vreinterpretq_s32_u32(vshrq_n_u32(c, 24)), fog), vdupq_n_s32(0));
        c = vbslq_u32(in, vsliq_n_u32(c, vreinterpretq_u32_s32(clear), 24), c);
        vst1q_lane_u32(reinterpret_cast<uint32_t*>(colour), c, 0);
        if (last >= 1)
            vst1q_lane_u32(reinterpret_cast<uint32_t*>(colour + colourStep), c, 1);
        if (last >= 2)
            vst1q_lane_u32(reinterpret_cast<uint32_t*>(colour + 2 * colourStep), c, 2);
        if (last >= 3)
            vst1q_lane_u32(reinterpret_cast<uint32_t*>(colour + 3 * colourStep), c, 3);
    }
    ret(cpu);
}

// 0x4083d0: from which depth to which a ball of mist (ball, camera, ..., time) reaches along the ray through each of the 64 x 64 cells.
void sub_4083d0(App* app, CPU& cpu)
{
    const reg32 ball = arg(cpu, 1), camera = arg(cpu, 2);
    if (word(0x4da1b0))
        *at<reg32>(0x4b8f90) = 1, *at<reg32>(0x4da1b0) = 0;
    if (!call(app, cpu, sub_4086f0, { ball, camera, arg(cpu, 5) }))
        return ret(cpu, 1);
    const float *centre = at<float>(ball + 0x28), *eye = at<float>(camera + 0x48), *axes = at<float>(camera + 0x24);
    const float radius = *at<float>(ball + 0x34), d[3] = { centre[0] - eye[0], centre[1] - eye[1], centre[2] - eye[2] };
    *at<reg32>(0x4da1b4) = word(ball + 0x48);
    float m[3];                                                     // the middle of the ball as the camera sees it
    for (int i = 0; i < 3; ++i)
        m[i] = axes[3 * i + 2] * d[2] + axes[3 * i + 1] * d[1] + axes[3 * i] * d[0];
    const float c = m[2] * m[2] + m[1] * m[1] + m[0] * m[0] - radius * radius;
    const float32x4_t empty = vreinterpretq_f32_u32(vdupq_n_u32(0xff7fc99e));
    float* cell = at<float>(word(0x4da1d8));
    const float *plane = at<float>(word(0x4da1e4)), *ray = at<float>(word(0x4da1e0));
    uint32x4_t seen = vdupq_n_u32(0);
    for (int row = 0; row < 64; ++row, plane += 3, cell += 128, ray += 192)
    {
        const bool misses = int32_t(bits(std::fabs(m[2] * plane[2] + m[0] * plane[0] + m[1] * plane[1]) - radius)) > 0;
        for (int i = 0; i < 64; i += 4)
        {
            float32x4x2_t ends = { { empty, empty } };
            if (!misses)
            {
                const float32x4x3_t r = vld3q_f32(ray + 3 * i);
                const float32x4_t a = vmlaq_f32(vmlaq_f32(vmulq_f32(r.val[2], r.val[2]), r.val[1], r.val[1]), r.val[0], r.val[0]);
                const float32x4_t b = vmlsq_n_f32(vmlsq_n_f32(vmulq_n_f32(r.val[2], -m[2]), r.val[1], m[1]), r.val[0], m[0]);
                const float32x4_t under = vsubq_f32(vmulq_f32(b, b), vmulq_n_f32(a, c));
                const uint32x4_t hit = vcleq_u32(vreinterpretq_u32_f32(under), vdupq_n_u32(0x80000000));
                if (any(hit))
                {
                    const float32x4_t s = root(under), scale = divide(vdupq_n_f32(1.0f), a), t = vmulq_f32(vsubq_f32(s, b), scale);
                    ends.val[0] = vbslq_f32(hit, vmulq_f32(vmulq_f32(vsubq_f32(vnegq_f32(b), s), scale), r.val[2]), empty);
                    ends.val[1] = vbslq_f32(hit, vmulq_f32(t, r.val[2]), empty);
                    seen = vorrq_u32(seen, vandq_u32(hit, vcgeq_s32(vreinterpretq_s32_f32(t), vdupq_n_s32(0))));
                }
            }
            vst2q_f32(cell + 2 * i, ends);
        }
    }
    if (any(seen))
        *at<reg32>(0x4b8f90) = 0;
    memcpy(cell + 128, cell, 128 * 4);                              // (one row too far down, in the game as well)
    ret(cpu, 1);
}

}

}
