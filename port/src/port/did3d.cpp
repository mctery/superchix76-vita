// did3d.dll for the Vita: the renderer driver of the game (32 cdecl functions it loads by name), written on pf::gxm.
//
// The Windows driver draws with Direct3D 6. The game transforms and lights its own vertices, so a draw is a list of
// screen positions with 1/w, a diffuse colour, a specular colour whose alpha is the fog factor (255: no fog), and up
// to two textures. A scene collects its draws per layer; EndScene draws the layers in ascending order, opaque draws
// before blended ones, then the 2D pictures of the mode.
//
// Two threads share the work. The game's own only notes a draw and leaves its vertices where the game wrote them. A helper on
// the core of the render thread, which has little to do meanwhile, brings them into the frame's memory, and when the scene ends
// it sorts the draws and hands the frame over, while the game already works on the next picture (see "The helper"). Most draws
// are parts of the game's meshes: of these only the mesh is noted, and the helper makes the vertices, too (fastmesh.cpp).
//
// Every frame has the size of the display. Where each part of the game's picture goes on it is said under "The display".
//
// The embedded fixed-function programs have one texture and no fog, so a draw becomes up to three passes:
//   1  texture * diffuse, the diffuse colour already multiplied by the fog factor
//   2  the second texture (multiplied, or blended by its alpha)
//   3  added: specular * factor + fog colour * (1 - factor), only when one of the vertices needs it
#include "mesh.h"
#include "neon.h"
#include "pace.h"
#include "record.h"

#include <lib/input.h>
#include <lib/heap.h>
#include <lib/library.h>
#include <lib/winapp.h>
#include <platform/config.h>
#include <platform/cores.h>
#include <platform/gxm.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/render.h>
#include <platform/sync.h>
#include <platform/time.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace port { uint32_t takeInputTime(); }                        // input.cpp
namespace win32 { void hidePointer(WinApplication* app); }          // mainloop.cpp

namespace did3d
{

using x86::reg32;
namespace render = pf::render;
typedef win32::WinApplication App;
typedef x86::CPU CPU;

namespace
{

enum : uint32_t
{
    VideoMemory     = 48 * 1024 * 1024,
    MaxTextureSize  = 1024,
    MagicDriver     = 0x44334400,
    MagicTexture    = 0x44334454,
    MagicImage      = 0x00990033,
    MagicPicture    = 0x66557799,
    HalfVertices    = MaxVertices + 5000,       // of the memory the game writes its draws into
    HalfIndices     = MaxIndices + 45000,
    Batch           = 1500          // vertices the helper gets at once
};

// D3DCMP and D3DBLEND values as in render::DrawState.
enum { CmpLess = 2, CmpEqual = 3, CmpLessEqual = 4, CmpAlways = 8 };
enum { BlendZero = 1, BlendOne = 2, BlendSrcColor = 3, BlendSrcAlpha = 5, BlendInvSrcAlpha = 6 };

struct PixelFormat
{
    uint32_t    bits, a, r, g, b;
};
const PixelFormat s_formats[] = { { 32, 0, 0xff0000, 0xff00, 0xff }, { 32, 0xff000000, 0xff0000, 0xff00, 0xff } };

struct Texture
{
    render::TextureStorage* storage;
    uint16_t    width, height;
    uint8_t     levels;
    bool        alpha, dirty;
    PixelFormat format;
    reg32       handle;
    reg32       copy[8];            // guest copies of the levels of a texture the game locks
};

struct Image                        // ImageLoad: a 2D bitmap with an optional colour key
{
    render::TextureStorage* storage;
    uint32_t    width, height;
    uint32_t    sides[2];           // of a page (emitPictures): the colour of its left and right end, 0xAARRGGBB
    bool        keyed;
    int         references;
    reg32       handle;
};

struct Picture                      // PictureAdd: an image shown at a place in one of the modes
{
    Image*      image;
    int         left, right, top, bottom;
    uint32_t    mode;
    reg32       handle;
};

// Render states copied into every draw (the 40-byte block of the original).
struct States
{
    uint32_t    factor;
    uint32_t    fog;
    uint32_t    depthFunc;
    uint32_t    cull;
    uint32_t    address[2][2];      // [u, v][stage]: 1 wrap, 2 mirror, 3 clamp, 4 border
    uint32_t    linear;
};

struct Draw
{
    uint8_t     type;               // 1 list, 2 strip, 3 fan
    uint8_t     blend;
    uint8_t     textureCount;
    uint8_t     operation[2];
    bool        added;              // a vertex needs the third pass
    uint8_t     place;              // Place
    uint32_t    layer;
    Texture*    texture[2];
    States      states;
    uint32_t    fogColour;
    const sc76::native::Mesh* mesh;         // the helper makes its vertices (fastmesh.cpp), or
    reg32       source, sourceIndices;      // what the game wrote
    const Vertex* vertices;         // in the frame's arena: diffuse is pass 1's colour, specular pass 3's
    const uint16_t* indices;        // there too
    uint32_t    vertexCount, indexCount;
    uint32_t    firstSpot, firstCorner;     // of a blended draw: its vertices in s_spots, its indices in s_corners
    uint32_t    next;                       // draw of its group
    uint32_t    margin;                     // 1 + its place in s_margins, 0: none
};

// Triangles beside a picture that is narrower than the display (see addMargin): drawn like the draw they belong to.
struct Margin { const Vertex* vertices; const uint16_t* indices; uint32_t vertexCount, indexCount; };
const uint32_t InMargin = ~0u;                  // Draw::margin of these triangles themselves

// The frame's arena is memory the GPU reads: quick to write in order, very slow to read for the CPU. So the positions and
// indices of blended draws, which are sorted and compared, are kept here as well.
struct Spot { float x, y, z; };

struct Layer
{
    uint32_t    id, sort, order;    // sort 1: as submitted, 2: by depth (order 1: far to near)
};

struct Triangle
{
    uint32_t    draw;
    uint16_t    index[3];
    float       depth;
};

// An array that grows and is not cleared: only for plain data that is written at once.
template<class T> struct Pile
{
    T*          data = nullptr;
    uint32_t    count = 0, capacity = 0;
    T* add(uint32_t n)
    {
        if (count + n > capacity)
        {
            capacity = std::max(count + n, capacity * 2);
            data = static_cast<T*>(realloc(data, capacity * sizeof(T)));
        }
        count += n;
        return data + count - n;
    }
    void reserve(uint32_t n) { const uint32_t have = count; add(n); count = have; }
    T* take(uint32_t n) { count = 0; return add(n); }       // for n values, the old ones are lost
    T& operator[](uint32_t i) { return data[i]; }
};

// The draws of one layer, opaque or blended, in the order they came.
struct Group { uint64_t key; uint32_t first, last, count; };

template<class T> inline void zero(T& object)               // a few words: quicker than memset
{
    static_assert(sizeof(T) % 4 == 0, "words");
    uint32_t* p = reinterpret_cast<uint32_t*>(&object);
    uint32_t n = sizeof(T) / 4;
    for (; n >= 4; n -= 4, p += 4)
        vst1q_u32(p, vdupq_n_u32(0));
    for (; n; --n)
        *p++ = 0;
}

// ---- State ---------------------------------------------------------------------------------------------------------

reg32                       s_driver;
uint32_t                    s_width = 640, s_height = 480, s_bits = 16;
uint32_t                    s_mode = 2;             // SetState 9: 1 pictures only, 2 scenes
uint32_t                    s_background;           // 0xRRGGBB
uint32_t                    s_fogColor;
float                       s_fogStart, s_fogEnd;
States                      s_states;
bool                        s_vsync = true;

enum Place : uint8_t { Whole, AtLeft, InMiddle, AtRight, Places };

render::DepthStorage*       s_depth;
render::Frame*              s_frame;                // open for the game's draws, or none
render::Frame*              s_target;               // the frame being made, also after the game's part of it has ended
uint32_t                    s_vertexConstants[Places][2];   // diffuse used, white
uint32_t                    s_fragmentConstants[2]; // texture * colour; colour with the texture's alpha
uint8_t                     s_layoutBase, s_layoutSecond, s_layoutAdded;

bool                        s_sceneOpen;
bool                        s_hidden;               // the game draws, but nothing of it goes any further (hide)
uint32_t                    s_sceneFlags;
Pile<Draw>                  s_draws;
std::vector<Layer>          s_layers;

// The helper's, between the begin of a scene and its end.
std::vector<Triangle>       s_triangles;
std::vector<Group>          s_groups;
std::vector<Margin>         s_margins;
Pile<Spot>                  s_spots;
Pile<uint16_t>              s_corners, s_list;      // s_list: triangles on their way to emitBlended
Pile<float>                 s_boxes;                // there: left, top, right and bottom ends of each triangle

// Guest memory the game writes its draws into, one behind the other. It is used in two halves, so that the game writes into
// the same few kilobytes, which are in the cache, again and again: it changes over as soon as the helper is done with the other.
reg32                       s_vertexPool, s_indexPool;
uint32_t                    s_half, s_verticesUsed, s_indicesUsed;      // of the half in use
uint32_t                    s_leftAt;               // the other half is free when so many draws are taken
bool                        s_drawOpen;
Draw                        s_draw;
uint32_t                    s_reserved, s_used;

std::vector<Texture*>       s_textures;
std::vector<Picture*>       s_pictures;
uint32_t                    s_textureBytes;

uint32_t                    s_scenes, s_frames, s_fpsFrames, s_fpsTime;
float                       s_fps;
uint32_t                    s_triangleCount, s_drawCount, s_lastTriangles, s_lastDraws;
uint32_t                    s_gpuUs;                // for the log: the game's thread has waited for the GPU
int                         s_dump = -1;            // debug_frame_dump: log every draw of each n-th frame
bool                        s_dumping, s_dumpNext;      // s_dumpNext: the "dump" command of a test script

// ---- Helpers -------------------------------------------------------------------------------------------------------

pf::gxm::Device& gpu()                              { return pf::gxm::Device::get(); }
template<class T> T* guest(reg32 address)           { return address ? reinterpret_cast<T*>(win32::g_guestBase + address) : nullptr; }
reg32 arg(CPU& cpu, int n)                          { reg32 v; memcpy(&v, win32::g_guestBase + cpu.esp + 4 * n, 4); return v; }
void ret(CPU& cpu, reg32 value)                     { cpu.eax = value; cpu.esp += 4; }
float asFloat(reg32 bits)                           { float f; memcpy(&f, &bits, 4); return f; }
bool powerOfTwo(uint32_t v)                         { return v && !(v & (v - 1)); }
uint32_t nextPower(uint32_t v)                      { uint32_t p = 1; while (p < v) p *= 2; return p; }


// Host objects behind guest handles: the handle block keeps the object's address in its sixth word.
reg32 newHandle(uint32_t magic, uint32_t bytes, void* object)
{
    const reg32 handle = win32::heap::allocate(bytes, true);
    if (reg32* words = guest<reg32>(handle))
    {
        words[0] = magic;
        words[5] = reg32(reinterpret_cast<uintptr_t>(object));
    }
    return handle;
}

template<class T> T* object(reg32 handle, uint32_t magic)
{
    const reg32* words = guest<reg32>(handle);
    if (!words || words[0] != magic)
        return nullptr;
    return reinterpret_cast<T*>(uintptr_t(words[5]));
}

void freeHandle(reg32 handle)
{
    if (reg32* words = guest<reg32>(handle))
    {
        words[0] = words[5] = 0;
        win32::heap::release(handle);
    }
}

uint32_t pixelBytes(uint32_t bits)                  { return bits <= 8 ? 1 : bits == 16 ? 2 : bits == 24 ? 3 : 4; }

// One channel of a source format as 8 bits.
struct Channel
{
    uint32_t mask, shift, maximum;
    explicit Channel(uint32_t m) : mask(m), shift(m ? __builtin_ctz(m) : 0), maximum(m ? m >> shift : 0) {}
    uint32_t operator()(uint32_t p, uint32_t missing) const
    {
        if (!mask) return missing;
        const uint32_t v = (p & mask) >> shift;
        return maximum == 255 ? v : (v * 255 + maximum / 2) / maximum;
    }
};

// Rows of source pixels to 0xAARRGGBB; with a key, pixels of that colour become transparent and the others opaque.
void convert(const PixelFormat& f, const uint8_t* source, uint32_t pitch, uint32_t width, uint32_t height, uint32_t* out,
             uint32_t outStride, bool keyed, uint32_t key)
{
    const uint32_t bytes = pixelBytes(f.bits);
    const uint32_t colour = f.r | f.g | f.b;
    const bool direct = bytes == 4 && f.r == 0xff0000 && f.g == 0xff00 && f.b == 0xff && (f.a == 0xff000000 || !f.a);
    const Channel a(f.a), r(f.r), g(f.g), b(f.b);
    for (uint32_t y = 0; y < height; ++y, source += pitch, out += outStride)
    {
        const uint8_t* s = source;
        if (direct && !keyed)
        {
            const uint32_t opaque = f.a ? 0 : 0xff000000;
            uint32_t x = 0;
            for (; x + 8 <= width; x += 8)
            {
                vst1q_u32(out + x, vorrq_u32(vreinterpretq_u32_u8(vld1q_u8(s + 4 * x)), vdupq_n_u32(opaque)));
                vst1q_u32(out + x + 4, vorrq_u32(vreinterpretq_u32_u8(vld1q_u8(s + 4 * x + 16)), vdupq_n_u32(opaque)));
            }
            for (; x < width; ++x)
            {
                memcpy(out + x, s + 4 * x, 4);
                out[x] |= opaque;
            }
            continue;
        }
        for (uint32_t x = 0; x < width; ++x, s += bytes)
        {
            uint32_t p = 0;
            memcpy(&p, s, bytes);
            uint32_t c = direct ? (f.a ? p : p | 0xff000000) : a(p, 255) << 24 | r(p, 0) << 16 | g(p, 0) << 8 | b(p, 0);
            if (keyed)
                c = (p & colour) == (key & colour) ? 0 : c | 0xff000000;
            out[x] = c;
        }
    }
}

// ---- Textures ------------------------------------------------------------------------------------------------------

void upload(Texture& t, const uint8_t* const* levels)
{
    const bool busy = t.storage && gpu().busy(*t.storage);
    if (!t.storage || busy)
    {
        render::TextureDesc desc = { pf::texture::FormatARGB8888, t.levels, false, false, t.width, t.height };
        render::TextureStorage* fresh = gpu().createTexture(desc);
        if (!fresh)
        {
            LOG_ONCE("did3d: no GPU memory for a %ux%u texture", t.width, t.height);
            return;
        }
        if (t.storage)
            gpu().release(t.storage);
        t.storage = fresh;
    }
    static std::vector<uint32_t> s_pixels;
    for (uint32_t l = 0; l < t.levels; ++l)
    {
        if (!levels[l])
            continue;
        const uint32_t w = std::max(1, t.width >> l), h = std::max(1, t.height >> l);
        if (port::recording())
            port::recordPixels(levels[l], w * h * pixelBytes(t.format.bits));
        if (t.format.bits == 32 && t.format.a == 0xff000000 && t.format.r == 0xff0000 && t.format.g == 0xff00 && t.format.b == 0xff)
        {
            gpu().writeTexture(t.storage, 0, l, levels[l], w * 4);      // as the GPU wants them
            continue;
        }
        s_pixels.resize(w * h);
        convert(t.format, levels[l], w * pixelBytes(t.format.bits), w, h, s_pixels.data(), w, false, 0);
        gpu().writeTexture(t.storage, 0, l, s_pixels.data(), w * 4);
    }
    t.dirty = false;
}

void settleEnd();

// Uploads what the game wrote since the last use.
render::TextureStorage* ready(Texture& t)
{
    if (t.dirty)
    {
        const uint8_t* levels[8];
        for (int i = 0; i < 8; ++i)
            levels[i] = guest<uint8_t>(t.copy[i]);
        upload(t, levels);
    }
    return t.storage;
}

// LoadTexture description: 0 size, 1 flags (8 DDS file, 0x10 and 0x20 lockable), 2 width, 3 height, 4 format,
// 9 level count, 10 level data.
void LoadTexture(App*, CPU& cpu)
{
    settleEnd();
    reg32* out = guest<reg32>(arg(cpu, 2));
    const reg32* d = guest<reg32>(arg(cpu, 3));
    *out = 0;
    PixelFormat format;
    memcpy(&format, d + 4, sizeof(format));
    const uint32_t width = d[2], height = d[3];
    if (d[1] & 8)
    {
        LOG_ONCE("did3d: LoadTexture of a DDS file is not supported");
        return ret(cpu, 0);
    }
    if (!powerOfTwo(width) || !powerOfTwo(height) || width > MaxTextureSize || height > MaxTextureSize || !format.r)
    {
        pf::logError("did3d: LoadTexture %ux%u, %u bits refused", unsigned(width), unsigned(height), unsigned(format.bits));
        return ret(cpu, 0);
    }
    Texture* t = new Texture();
    t->width = uint16_t(width);
    t->height = uint16_t(height);
    t->format = format;
    t->alpha = format.a != 0;
    const uint8_t* levels[8] = {};
    uint32_t count = std::min<uint32_t>(d[9], 8), bytes = 0;
    for (uint32_t l = 0; l < count && (width >> l) && (height >> l); ++l)
    {
        levels[l] = guest<uint8_t>(d[10 + l]);
        bytes += (width >> l) * (height >> l) * pixelBytes(format.bits);
        t->levels = uint8_t(l + 1);
    }
    if (!t->levels)
    {
        delete t;
        return ret(cpu, 0);
    }
    if (d[1] & 0x30)
    {
        for (uint32_t l = 0; l < t->levels; ++l)
        {
            const uint32_t size = (width >> l) * (height >> l) * pixelBytes(format.bits);
            t->copy[l] = win32::heap::allocate(size, true);
            if (t->copy[l] && levels[l])
                memcpy(guest<uint8_t>(t->copy[l]), levels[l], size);
        }
    }
    upload(*t, levels);
    t->handle = newHandle(MagicTexture, 0x78, t);
    reg32* words = guest<reg32>(t->handle);
    if (!t->storage || !words)
    {
        delete t;
        return ret(cpu, 0);
    }
    static uint32_t s_id = 0;
    words[1] = ++s_id;
    words[2] = (t->alpha ? 0x20 : 0) | (d[1] & 0x10 ? 0x500 : 0) | (d[1] & 0x20 ? 0x600 : 0);
    words[3] = bytes;
    words[8] = t->copy[0];
    s_textures.push_back(t);
    s_textureBytes += bytes;
    *out = t->handle;
    ret(cpu, 1);
}

void QueryTexture(App*, CPU& cpu)
{
    const reg32* d = guest<reg32>(arg(cpu, 2));
    *guest<reg32>(arg(cpu, 3)) = d[1] & 8 ? 0 : 1;
    ret(cpu, 1);
}

void ConvertTexture(App*, CPU& cpu)                 { LOG_ONCE("did3d: ConvertTexture"); ret(cpu, 0); }

// The game keeps handles of textures it unloads only until the draws using them are shown; frames in flight keep the
// storage (Device::release). Draws of an open scene may still name the texture, so it goes before the next one.
std::vector<Texture*> s_unloaded;

void destroyUnloaded()
{
    for (Texture* t : s_unloaded)
    {
        if (t->storage)
            gpu().release(t->storage);
        for (reg32 copy : t->copy)
            if (copy)
                win32::heap::release(copy);
        const reg32* words = guest<reg32>(t->handle);
        s_textureBytes -= words[3];
        freeHandle(t->handle);
        s_textures.erase(std::remove(s_textures.begin(), s_textures.end(), t), s_textures.end());
        delete t;
    }
    s_unloaded.clear();
}

void UnloadTexture(App*, CPU& cpu)
{
    reg32* handle = guest<reg32>(arg(cpu, 2));
    Texture* t = object<Texture>(*handle, MagicTexture);
    *handle = 0;
    if (!t)
        return ret(cpu, 0);
    s_unloaded.push_back(t);
    if (!s_sceneOpen)
    {
        settleEnd();
        destroyUnloaded();
    }
    ret(cpu, 1);
}

// LockTexture(driver, texture, flags, level mask, out): out = width, height, bits, A, R, G, B, pitch, pointer.
void LockTexture(App*, CPU& cpu)
{
    settleEnd();                        // it may be about to read what the game wrote there last
    Texture* t = object<Texture>(arg(cpu, 2), MagicTexture);
    reg32* out = guest<reg32>(arg(cpu, 5));
    if (!t || !t->copy[0])
        return ret(cpu, 0);
    out[0] = t->width;
    out[1] = t->height;
    memcpy(out + 2, &t->format, sizeof(t->format));
    out[7] = t->width * pixelBytes(t->format.bits);
    out[8] = t->copy[0];
    ret(cpu, 1);
}

void UnlockTexture(App*, CPU& cpu)
{
    Texture* t = object<Texture>(arg(cpu, 2), MagicTexture);
    if (t && t->copy[0])
        t->dirty = true;
    ret(cpu, 1);
}

// New level data for a texture: 0 size, 1 flags, 4 level data.
void ReloadTexture(App*, CPU& cpu)
{
    settleEnd();
    Texture* t = object<Texture>(arg(cpu, 2), MagicTexture);
    const reg32* d = guest<reg32>(arg(cpu, 3));
    if (!t || d[1])
        return ret(cpu, 0);
    const uint8_t* levels[8];
    for (int i = 0; i < 8; ++i)
        levels[i] = i < t->levels ? guest<uint8_t>(d[4 + i]) : nullptr;
    for (int i = 0; i < t->levels; ++i)
        if (t->copy[i] && levels[i])
            memcpy(guest<uint8_t>(t->copy[i]), levels[i], (t->width >> i) * (t->height >> i) * pixelBytes(t->format.bits));
    upload(*t, levels);
    ret(cpu, 1);
}

void GetTextureFormats(App*, CPU& cpu)
{
    reg32* count = guest<reg32>(arg(cpu, 2));
    const reg32 available = sizeof(s_formats) / sizeof(s_formats[0]);
    if (*count < available)
    {
        *count = available;
        return ret(cpu, 0);
    }
    memcpy(guest<uint8_t>(arg(cpu, 3)), s_formats, sizeof(s_formats));
    *count = available;
    ret(cpu, 1);
}

// ---- Frames --------------------------------------------------------------------------------------------------------

void makeLayouts()
{
    render::VertexLayout layout;
    memset(&layout, 0, sizeof(layout));
    layout.stride = sizeof(Vertex);
    layout.count = 3;
    layout.positionT = true;
    layout.elements[0] = render::VertexElement{ render::UsagePosition, render::TypeFloat4, offsetof(Vertex, x) };
    layout.elements[1] = render::VertexElement{ render::UsageColor, render::TypeColor, offsetof(Vertex, diffuse) };
    layout.elements[2] = render::VertexElement{ render::UsageTex0, render::TypeFloat2, offsetof(Vertex, uv) };
    s_layoutBase = render::registerLayout(layout);
    layout.elements[2].offset = offsetof(Vertex, uv) + 8;
    s_layoutSecond = render::registerLayout(layout);
    layout.elements[1].offset = offsetof(Vertex, specular);
    layout.elements[2].offset = offsetof(Vertex, uv);
    s_layoutAdded = render::registerLayout(layout);
}

// ---- The display ---------------------------------------------------------------------------------------------------
//
// Nothing is stretched. The races are made for 960x544, the size of the display, and shown as they are. The menus are made for
// 640x480: they are shown as large as the height allows, in the middle, and what touches their left or right end goes on to the
// end of the display (addMargins). The instruments over a race are made for 4:3 as well, but the game stretches them to the
// width: they get their proportions back, and stay at the side of the display they are at.

const float Wide = pf::gxm::DisplayWidth, High = pf::gxm::DisplayHeight;
const uint32_t FirstInstrument = 0x8033;                // the layers from here on lie over the track
const uint32_t Flares = 0x803f, Countdown = 0x8045;     // the light of the lamps (caRENDERPRIORITY_FLARE); 3, 2, 1, go! at the start
const uint32_t Needle = 0x8034;                         // the needle of the speedometer, and the figures of the times

inline bool narrow()                                { return s_width * pf::gxm::DisplayHeight < s_height * pf::gxm::DisplayWidth; }

struct Canvas { float scaleX, scaleY, left, top; };     // from the game's picture to the display

Canvas canvas(int place)
{
    const float scale = std::min(Wide / s_width, High / s_height);
    Canvas c = { scale, scale, (Wide - s_width * scale) * 0.5f, (High - s_height * scale) * 0.5f };
    if (place != Whole)
    {
        c.scaleX = scale * (High * 4.0f / 3.0f) / Wide;
        c.left = (Wide - s_width * c.scaleX) * (place == AtLeft ? 0.0f : place == InMiddle ? 0.5f : 1.0f);
    }
    return c;
}

// An instrument belongs to the side it is at: the laps, the place and the times are at the left, the map and the speed at the
// right. The menu over a race (its box, its lines, the stars beside them) is in the middle. Something over the whole width, like
// a picture that fades, is none of these. Two layers over the track are no instruments: the game draws them with the camera of
// the race, as the track itself. The flares shine on the lamps of the cars, and 3, 2, 1, go! fly in front of the camera.
Place placeOf(uint32_t layer, const Vertex* v, uint32_t count)
{
    if (layer == Flares || layer == Countdown)
        return Whole;
    float left = v[0].x, right = left;
    for (uint32_t i = 1; i < count; ++i)
        left = std::min(left, v[i].x), right = std::max(right, v[i].x);
    if (right - left > 0.9f * s_width)
        return Whole;
    if (layer == 0x8052 || layer == 0x8055 || layer == 0x8056)
        return InMiddle;
    return right < 0.32f * s_width ? AtLeft : left > 0.68f * s_width ? AtRight : InMiddle;
}

// The needle of the speedometer (SpdArr, 64x64, on layer 0x8034) turns around its hub, at (0.5, 0.883) of the picture. In the race
// picture of 960x544 the game draws the instruments 1.32 times too wide: it makes the needle 1.5 times as wide and 1.13 times as long
// as at 640x480 and then turns it. The canvas of a side narrows x by 0.756, which is right for what stands upright, but shears a
// needle that leans: its hub became an oval that leaned with it, and the needle pointed a few degrees beside the speed. This gives
// it the width it has at 640x480 across its own length, around the hub, which stays where the canvas puts it.
void straightenNeedle(Vertex* v, uint32_t count)
{
    const float HubU = 0.5f, HubV = 0.883f, Narrower = High * 4.0f / 3.0f / Wide;     // the canvas: scaleX / scaleY
    float u0 = v[0].uv[0][0], u1 = u0, w0 = v[0].uv[0][1], w1 = w0;
    for (uint32_t i = 1; i < count; ++i)
    {
        u0 = std::min(u0, v[i].uv[0][0]), u1 = std::max(u1, v[i].uv[0][0]);
        w0 = std::min(w0, v[i].uv[0][1]), w1 = std::max(w1, v[i].uv[0][1]);
    }
    if (u1 - u0 < 0.01f || w1 - w0 < 0.01f)
        return;
    const Vertex *origin = nullptr, *across = nullptr, *along = nullptr;   // the corners at (u0, w0), (u1, w0), (u0, w1)
    const float nearU = 0.01f * (u1 - u0), nearW = 0.01f * (w1 - w0);         // the game's coordinates of a side differ a little
    for (uint32_t i = 0; i < count; ++i)
    {
        const bool left = v[i].uv[0][0] - u0 < nearU, right = u1 - v[i].uv[0][0] < nearU;
        const bool top = v[i].uv[0][1] - w0 < nearW, bottom = w1 - v[i].uv[0][1] < nearW;
        if (left && top)
            origin = &v[i];
        else if (right && top)
            across = &v[i];
        else if (left && bottom)
            along = &v[i];
    }
    if (!origin || !across || !along)
        return;
    const float ux = across->x - origin->x, uy = across->y - origin->y, wx = along->x - origin->x, wy = along->y - origin->y;
    if (std::fabs(ux * wx + uy * wy) > 0.02f * std::sqrt((ux * ux + uy * uy) * (wx * wx + wy * wy)))
        return;                                                     // not the turned rectangle the game makes
    const float hubS = (HubU - u0) / (u1 - u0), hubR = (HubV - w0) / (w1 - w0);
    const float hubX = origin->x + hubS * ux + hubR * wx, hubY = origin->y + hubS * uy + hubR * wy;
    for (uint32_t i = 0; i < count; ++i)
    {
        const float s = (v[i].uv[0][0] - u0) / (u1 - u0) - hubS, r = (v[i].uv[0][1] - w0) / (w1 - w0) - hubR;
        v[i].x = hubX + s * ux + r * wx / Narrower;                // the canvas multiplies x by Narrower
        v[i].y = hubY + s * uy * Narrower + r * wy;
    }
}

uint32_t vertexConstants(const Canvas& c, bool white)
{
    uint32_t offset = render::NoConstants;
    float* memory = render::allocateConstants(*s_target, sizeof(render::FixedVertexConstants) / 4, &offset);
    if (!memory)
        return offset;
    render::FixedVertexConstants& v = *reinterpret_cast<render::FixedVertexConstants*>(memory);
    memset(&v, 0, sizeof(v));
    v.screen[0] = 2.0f * c.scaleX / Wide;               // the centres of pixels are at integers, in both pictures
    v.screen[1] = -2.0f * c.scaleY / High;
    v.screen[2] = 2.0f * (c.left + 0.5f * c.scaleX - 0.5f) / Wide - 1.0f;
    v.screen[3] = 1.0f - 2.0f * (c.top + 0.5f * c.scaleY - 0.5f) / High;
    v.texMatrix[0] = v.texMatrix[5] = v.texMatrix[10] = v.texMatrix[15] = 1.0f;
    v.texPad[2] = 1.0f;
    v.texPad[3] = -1.0f;
    for (float& m : v.diffuseMask)
        m = white ? 0.0f : 1.0f;
    return offset;
}

uint32_t fragmentConstants(bool alphaOnly)
{
    uint32_t offset = render::NoConstants;
    float* memory = render::allocateConstants(*s_target, sizeof(render::FixedFragmentConstants) / 4, &offset);
    if (!memory)
        return offset;
    render::FixedFragmentConstants& p = *reinterpret_cast<render::FixedFragmentConstants*>(memory);
    memset(&p, 0, sizeof(p));
    for (int i = 0; i < 4; ++i)
    {
        p.textureMask[i] = alphaOnly && i < 3 ? 0.0f : 1.0f;
        p.scale[i] = 1.0f;
    }
    return offset;
}

void openFrame(App* app, CPU& cpu)
{
    if (s_frame)
        return;
    if (!s_depth && !(s_depth = gpu().createDepth(pf::gxm::DisplayWidth, pf::gxm::DisplayHeight, 1)))
        pf::fatal("did3d: no GPU memory for a depth surface");
    app->unlockContext(cpu);
    // One picture may be drawn while the game makes the next one, not more: that keeps the time between reading the pad and
    // showing the result short when the GPU is the slower one.
    const uint32_t before = pf::perf::now();
    gpu().limitFramesAhead(1);
    s_target = s_frame = gpu().beginFrame(pf::gxm::DisplayWidth, pf::gxm::DisplayHeight);
    const uint32_t waited = pf::perf::now() - before;
    s_gpuUs += waited;
    port::pace::waited(waited);
    app->lockContext(cpu);
    render::Frame& f = *s_frame;
    render::Scene& s = f.scenes[f.sceneCount++];
    memset(&s, 0, sizeof(s));
    s.target.depth = s_depth;
    s.width = pf::gxm::DisplayWidth;
    s.height = pf::gxm::DisplayHeight;
    s.clearDepth = 1.0f;
    s.depthCleared = true;
    s_depth->lastUse = f.index;
    f.viewports[f.viewportCount++] = render::Viewport{ 0, 0, Wide, High, 0.0f, 1.0f };
    for (int place = 0; place < (narrow() ? 1 : Places); ++place)
        for (int white = 0; white < 2; ++white)
            s_vertexConstants[place][white] = vertexConstants(canvas(place), white != 0);
    s_fragmentConstants[0] = fragmentConstants(false);
    s_fragmentConstants[1] = fragmentConstants(true);
    s_triangleCount = s_drawCount = 0;
    s_dumping = (s_dump > 0 && f.index % uint32_t(s_dump) == 0) || s_dumpNext;
    s_dumpNext = false;
    if (s_dumping)
        pf::logInfo("dump: frame %u %ux%u", unsigned(f.index), unsigned(s_width), unsigned(s_height));
}

render::DrawCall* newCall()
{
    render::Frame& f = *s_target;
    if (f.drawCount == f.drawCapacity)
    {
        LOG_ONCE("did3d: draw limit of a frame reached");
        return nullptr;
    }
    render::DrawCall& d = f.draws[f.drawCount++];
    f.scenes[0].drawCount = f.drawCount;
    zero(d);
    d.state.colorMask = 0xf;
    d.state.cullMode = 1;
    return &d;
}

void clear(bool colour, bool depth)
{
    if (depth && !s_target->drawCount)
        depth = false;                  // the frame starts with a cleared depth surface
    if (!colour && !depth)
        return;
    render::DrawCall* d = newCall();
    if (!d)
        return;
    static uint8_t s_layout = 0xff;
    if (s_layout == 0xff)
    {
        render::VertexLayout layout;
        memset(&layout, 0, sizeof(layout));
        layout.stride = 12;
        layout.count = 1;
        layout.elements[0] = render::VertexElement{ render::UsagePosition, render::TypeFloat3, 0 };
        s_layout = render::registerLayout(layout);
    }
    d->state.layout = s_layout;
    d->state.vertexProgram = render::VpClear;
    d->state.fragmentProgram = render::FpClear;
    d->state.primitive = render::PrimitiveFan;
    d->state.colorMask = colour ? 0xf : 0;
    d->state.depthEnable = d->state.depthWrite = depth ? 1 : 0;
    d->state.depthFunc = CmpAlways;
    float* v = static_cast<float*>(render::allocateVertices(*s_target, 48));
    float* c = render::allocateConstants(*s_target, sizeof(render::ClearFragmentConstants) / 4, &d->fragmentConstants);
    if (!v || !c)
    {
        d->count = 0;
        return;
    }
    const float ex = 1.0f / Wide, ey = 1.0f / High;     // half a pixel: centres are at integers
    const float l = -1.0f - ex, r = 1.0f - ex, t = 1.0f + ey, b = -1.0f + ey;
    const float quad[12] = { l, t, 1, r, t, 1, r, b, 1, l, b, 1 };
    memcpy(v, quad, sizeof(quad));
    memset(c, 0, sizeof(render::ClearFragmentConstants));
    float* rgba = reinterpret_cast<render::ClearFragmentConstants*>(c)->color;
    rgba[0] = (s_background >> 16 & 0xff) / 255.0f;
    rgba[1] = (s_background >> 8 & 0xff) / 255.0f;
    rgba[2] = (s_background & 0xff) / 255.0f;
    rgba[3] = 1.0f;
    d->vertices = v;
    d->count = d->vertexCount = 4;
    d->vertexConstants = render::NoConstants;
}

uint8_t address(uint32_t mode)  { return mode == 2 ? render::AddressMirror : mode == 1 ? render::AddressWrap : render::AddressClamp; }

void bind(render::DrawCall& c, Texture& t, const States& s, int stage)
{
    render::TextureStorage* storage = ready(t);
    c.state.textures[0] = storage;
    if (storage)
        storage->lastUse = s_target->index;
    render::Sampler& sampler = c.state.samplers[0];
    sampler.addressU = address(s.address[0][stage]);
    sampler.addressV = address(s.address[1][stage]);
    sampler.filter = s.linear ? 3 : 0;
    sampler.mip = t.levels > 1 ? render::MipPoint : render::MipNone;
}

// The passes of one draw, over its own indices or a list picked by the depth sort.
void emit(const Draw& d, const uint16_t* indices, uint32_t count, uint8_t primitive)
{
    if (!count)
        return;
    const uint8_t depthFunc = uint8_t(d.states.depthFunc);
    auto start = [&](uint8_t layout, bool textured) -> render::DrawCall* {
        render::DrawCall* c = newCall();
        if (!c)
            return nullptr;
        c->state.vertexProgram = render::VpFixedScreen;
        c->state.fragmentProgram = textured ? render::FpFixedTexture : render::FpFixedColor;
        c->state.layout = layout;
        c->state.primitive = primitive;
        c->state.depthEnable = 1;
        c->state.depthFunc = depthFunc == CmpLess ? uint8_t(CmpLessEqual) : depthFunc;
        c->state.cullMode = uint8_t(d.states.cull);
        c->vertexConstants = s_vertexConstants[d.place][0];
        c->fragmentConstants = s_fragmentConstants[0];
        c->vertices = d.vertices;
        c->indices = indices;
        c->count = count;
        c->vertexCount = d.vertexCount;
        ++s_drawCount;
        return c;
    };
    const bool textured = d.textureCount > 0 && d.texture[0];
    if (render::DrawCall* c = start(s_layoutBase, textured))
    {
        if (textured)
            bind(*c, *d.texture[0], d.states, 0);
        c->state.depthFunc = depthFunc;
        c->state.depthWrite = 1;
        c->state.blendEnable = d.blend;
        c->state.srcBlend = BlendSrcAlpha;
        c->state.dstBlend = BlendInvSrcAlpha;
    }
    if (d.textureCount > 1 && d.texture[1])
    {
        if (render::DrawCall* c = start(s_layoutSecond, true))
        {
            bind(*c, *d.texture[1], d.states, 1);
            c->vertexConstants = s_vertexConstants[d.place][1];
            c->state.blendEnable = 1;
            const bool decal = d.texture[1]->alpha && d.operation[1] != 0;
            c->state.srcBlend = decal ? BlendSrcAlpha : BlendZero;
            c->state.dstBlend = decal ? BlendInvSrcAlpha : BlendSrcColor;
        }
    }
    if (d.added)
    {
        const bool alpha = d.blend && textured;
        if (render::DrawCall* c = start(s_layoutAdded, alpha))
        {
            if (alpha)
            {
                bind(*c, *d.texture[0], d.states, 0);
                c->fragmentConstants = s_fragmentConstants[1];
            }
            c->state.blendEnable = 1;
            c->state.srcBlend = d.blend ? BlendSrcAlpha : BlendOne;
            c->state.dstBlend = BlendOne;
        }
    }
    const uint32_t emitted = primitive == render::PrimitiveTriangles ? count / 3 : count - 2;
    s_triangleCount += emitted;
    if (port::recording() && d.margin != InMargin)
        port::recordCall(emitted * 31 + d.layer);
}

struct Corners { float32x4_t x, y; };                       // of a triangle: 0, 1, 2, 0

// Whether an edge of a triangle has the whole other one on its outer side.
inline bool parted(const Corners& a, const Corners& b)
{
    const float32x4_t qx = vextq_f32(a.x, a.x, 1), qy = vextq_f32(a.y, a.y, 1), rx = vextq_f32(a.x, qx, 2), ry = vextq_f32(a.y, qy, 2);
    const float32x4_t nx = vsubq_f32(a.y, qy), ny = vsubq_f32(qx, a.x);
    const float32x4_t inside = vmlaq_f32(vmulq_f32(nx, vsubq_f32(rx, a.x)), ny, vsubq_f32(ry, a.y)), zero = vdupq_n_f32(0.0f);
    const auto outer = [&](float32x4_t x, float32x4_t y) {
        return notMore(vmulq_f32(vmlaq_f32(vmulq_f32(nx, vsubq_f32(x, a.x)), ny, vsubq_f32(y, a.y)), inside), zero);
    };
    const uint32x4_t apart = vandq_u32(vandq_u32(outer(vdupq_lane_f32(vget_low_f32(b.x), 0), vdupq_lane_f32(vget_low_f32(b.y), 0)),
                                                 outer(vdupq_lane_f32(vget_low_f32(b.x), 1), vdupq_lane_f32(vget_low_f32(b.y), 1))),
                                       outer(vdupq_lane_f32(vget_high_f32(b.x), 0), vdupq_lane_f32(vget_high_f32(b.y), 0)));
    return any(vsetq_lane_u32(0, apart, 3)) != 0;
}

// Whether two triangles cover a common part of the screen. Neighbours with a common edge do not.
bool overlap(const Spot* v, const uint16_t* a, const uint16_t* b)
{
    const float32x2_t none = vdup_n_f32(0.0f);              // added: there is only one zero then
    const float32x2_t a0 = vadd_f32(vld1_f32(&v[a[0]].x), none), a1 = vadd_f32(vld1_f32(&v[a[1]].x), none), a2 = vadd_f32(vld1_f32(&v[a[2]].x), none);
    const float32x2_t b0 = vadd_f32(vld1_f32(&v[b[0]].x), none), b1 = vadd_f32(vld1_f32(&v[b[1]].x), none), b2 = vadd_f32(vld1_f32(&v[b[2]].x), none);
    const uint32x4_t b01 = vreinterpretq_u32_f32(vcombine_f32(b0, b1)), b20 = vreinterpretq_u32_f32(vcombine_f32(b2, b2));
    const auto same = [&](float32x2_t p) {
        const uint32x4_t q = vreinterpretq_u32_f32(vcombine_f32(p, p)), one = vceqq_u32(q, b01), two = vceqq_u32(q, b20);
        const uint32x2_t both = vpmin_u32(vget_low_u32(one), vget_high_u32(one)), last = vpmin_u32(vget_low_u32(two), vget_low_u32(two));
        return vpadd_u32(both, vreinterpret_u32_u64(vshr_n_u64(vreinterpret_u64_u32(last), 32)));       // minus the number of equal corners
    };
    const uint32x2_t common = vadd_u32(vadd_u32(same(a0), same(a1)), same(a2));
    if (int32_t(vget_lane_u32(vpadd_u32(common, common), 0)) <= -2)
        return false;
    const auto corners = [](float32x2_t p0, float32x2_t p1, float32x2_t p2) {
        const float32x2x2_t first = vtrn_f32(p0, p1), second = vtrn_f32(p2, p0);
        return Corners{ vcombine_f32(first.val[0], second.val[0]), vcombine_f32(first.val[1], second.val[1]) };
    };
    const Corners ca = corners(a0, a1, a2), cb = corners(b0, b1, b2);
    return !parted(ca, cb) && !parted(cb, ca);
}

// The same for a list of triangles of a blended draw. Its first pass also writes the depth of transparent parts, which would
// keep the later passes from a triangle of the same draw behind them (a tree is two crossed pictures, and the fog is a later
// pass). So a triangle that lies over an earlier one starts anew when those have had all their passes.
void emitBlended(const Draw& d, const uint16_t* triangles, uint32_t count)
{
    uint16_t* indices = static_cast<uint16_t*>(render::allocateVertices(*s_target, count * 2));
    if (!indices)
        return;
    memcpy(indices, triangles, count * 2);
    const Spot* spots = &s_spots[d.firstSpot];
    const uint32_t n = count / 3, room = (n + 7) & ~3u;
    uint32_t first = 0;
    if ((d.added || d.textureCount > 1) && n > 1)
    {
        // Most triangles lie apart, which the rectangles around them tell quickly.
        float *left = s_boxes.take(room * 4), *top = left + room, *right = top + room, *bottom = right + room;
        for (uint32_t t = 0; t < n; ++t)
        {
            const float32x2_t p0 = vld1_f32(&spots[triangles[t * 3]].x), p1 = vld1_f32(&spots[triangles[t * 3 + 1]].x),
                              p2 = vld1_f32(&spots[triangles[t * 3 + 2]].x);
            const float32x2_t low = vmin_f32(vmin_f32(p0, p1), p2), high = vmax_f32(vmax_f32(p0, p1), p2);
            vst1_lane_f32(left + t, low, 0);
            vst1_lane_f32(top + t, low, 1);
            vst1_lane_f32(right + t, high, 0);
            vst1_lane_f32(bottom + t, high, 1);
        }
        float l = left[0], t = top[0], r = right[0], b = bottom[0];         // around the triangles since the first
        for (uint32_t i = 1; i < n; ++i)
        {
            bool over = false;
            if (!(right[i] <= l || left[i] >= r || bottom[i] <= t || top[i] >= b))
            {
                const float32x4_t il = vdupq_n_f32(left[i]), it = vdupq_n_f32(top[i]), ir = vdupq_n_f32(right[i]), ib = vdupq_n_f32(bottom[i]);
                for (uint32_t k = first; k < i && !over; k += 4)
                {
                    const uint32x4_t apart = vorrq_u32(vorrq_u32(notMore(vld1q_f32(right + k), il), notMore(ir, vld1q_f32(left + k))),
                                                       vorrq_u32(notMore(vld1q_f32(bottom + k), it), notMore(ib, vld1q_f32(top + k))));
                    const uint32_t mask = vget_lane_u32(vreinterpret_u32_u8(vmovn_u16(vcombine_u16(vmovn_u32(apart), vmovn_u32(apart)))), 0);
                    if (mask == 0xffffffff)
                        continue;
                    for (uint32_t lane = 0; lane < 4 && k + lane < i && !over; ++lane)
                        over = !(mask >> (lane * 8) & 1) && overlap(spots, triangles + i * 3, triangles + (k + lane) * 3);
                }
            }
            if (over)
            {
                emit(d, indices + first * 3, (i - first) * 3, render::PrimitiveTriangles);
                first = i;
                l = left[i], t = top[i], r = right[i], b = bottom[i];
            }
            else
                l = std::min(l, left[i]), t = std::min(t, top[i]), r = std::max(r, right[i]), b = std::max(b, bottom[i]);
        }
    }
    emit(d, indices + first * 3, count - first * 3, render::PrimitiveTriangles);
}

void emit(const Draw& d)
{
    const uint8_t primitive = d.type == 1 ? render::PrimitiveTriangles : d.type == 2 ? render::PrimitiveStrip : render::PrimitiveFan;
    const uint32_t corners = d.indices ? d.indexCount : d.vertexCount;
    if (d.blend && (d.added || d.textureCount > 1) && corners > 3 && d.vertexCount <= 0xffff)
    {
        const uint32_t triangles = d.type == 1 ? corners / 3 : corners - 2;
        uint16_t* list = s_list.take(triangles * 3);
        auto corner = [&](uint32_t i) { return d.indices ? s_corners[d.firstCorner + i] : uint16_t(i); };
        for (uint32_t t = 0; t < triangles; ++t)
        {
            const uint32_t i = d.type == 1 ? t * 3 : t, odd = d.type == 2 && (t & 1);
            list[t * 3] = corner(d.type == 3 ? 0 : i);
            list[t * 3 + 1] = corner(i + (odd ? 2 : 1));
            list[t * 3 + 2] = corner(i + (odd ? 1 : 2));
        }
        emitBlended(d, list, triangles * 3);
    }
    else if (d.indices)
        emit(d, d.indices, d.indexCount, primitive);
    else
        emit(d, nullptr, d.vertexCount, primitive);
    if (d.margin)
    {
        const Margin& m = s_margins[d.margin - 1];
        Draw beside = d;
        beside.margin = InMargin;
        beside.vertices = m.vertices;
        beside.vertexCount = m.vertexCount;
        emit(beside, m.indices, m.indexCount, render::PrimitiveTriangles);
    }
}

Layer layerOf(uint32_t id)
{
    for (const Layer& l : s_layers)
        if (l.id == id)
            return l;
    return Layer{ id, 1, 1 };
}

// Blended draws of a layer by the depth of every triangle.
void emitSorted(const Draw* const* draws, uint32_t count, uint32_t order)
{
    s_triangles.clear();
    for (uint32_t n = 0; n < count; ++n)
    {
        const Draw& d = *draws[n];
        const uint32_t corners = d.indices ? d.indexCount : d.vertexCount;
        const Spot* spots = &s_spots[d.firstSpot];
        auto corner = [&](uint32_t i) { return d.indices ? s_corners[d.firstCorner + i] : uint16_t(i); };
        for (uint32_t i = 0; i + 2 < corners; i += d.type == 1 ? 3 : 1)
        {
            Triangle t;
            t.draw = n;
            t.index[0] = corner(d.type == 3 ? 0 : i);
            t.index[1] = corner(i + (d.type == 2 && (i & 1) ? 2 : 1));
            t.index[2] = corner(i + (d.type == 2 && (i & 1) ? 1 : 2));
            t.depth = spots[t.index[0]].z + spots[t.index[1]].z + spots[t.index[2]].z;
            s_triangles.push_back(t);
        }
    }
    if (order == 1)
        std::stable_sort(s_triangles.begin(), s_triangles.end(), [](const Triangle& a, const Triangle& b) { return a.depth > b.depth; });
    else
        std::stable_sort(s_triangles.begin(), s_triangles.end(), [](const Triangle& a, const Triangle& b) { return a.depth < b.depth; });
    uint16_t* indices = s_list.take(uint32_t(s_triangles.size() * 3));
    for (size_t i = 0; i < s_triangles.size();)
    {
        const size_t first = i;
        for (; i < s_triangles.size() && s_triangles[i].draw == s_triangles[first].draw; ++i)
            memcpy(indices + i * 3, s_triangles[i].index, 6);
        emitBlended(*draws[s_triangles[first].draw], indices + first * 3, uint32_t((i - first) * 3));
    }
}


// Puts a new draw behind the others of its layer.
void group(uint32_t draw)
{
    Draw& d = s_draws[draw];
    const uint64_t key = uint64_t(d.layer) << 8 | d.blend;
    static uint32_t s_last = 0;                         // the group of the draw before, most likely
    if (s_last >= s_groups.size() || s_groups[s_last].key != key)
        for (s_last = 0; s_last < s_groups.size() && s_groups[s_last].key != key; ++s_last)
            ;
    d.next = ~0u;
    if (s_last == s_groups.size())
        return s_groups.push_back(Group{ key, draw, draw, 1 });
    Group& g = s_groups[s_last];
    s_draws[g.last].next = draw;
    g.last = draw;
    ++g.count;
}

// The layers in ascending order, in each the opaque draws before the blended ones.
void emitScene()
{
    static std::vector<const Draw*> s_order;
    std::sort(s_groups.begin(), s_groups.end(), [](const Group& a, const Group& b) { return a.key < b.key; });
    for (const Group& g : s_groups)
    {
        const Layer layer = layerOf(uint32_t(g.key >> 8));
        if ((g.key & 0xff) && layer.sort == 2)
        {
            s_order.clear();
            for (uint32_t i = g.first; i != ~0u; i = s_draws[i].next)
                s_order.push_back(&s_draws[i]);
            emitSorted(s_order.data(), g.count, layer.order);
        }
        else
            for (uint32_t i = g.first; i != ~0u; i = s_draws[i].next)
                emit(s_draws[i]);
    }
}

// A rectangle of the game's picture, drawn at a place of the display: with a part of a texture, or in one colour (no texture).
bool emitQuad(uint32_t constants, float x0, float y0, float x1, float y1, render::TextureStorage* texture, const float (&uv)[4],
              uint32_t colour, bool blend)
{
    Vertex* v = static_cast<Vertex*>(render::allocateVertices(*s_target, 4 * sizeof(Vertex)));
    render::DrawCall* c = v ? newCall() : nullptr;
    if (!c)
        return false;
    const Vertex quad[4] = { { x0, y0, 0, 1, colour, 0, { { uv[0], uv[1] }, { 0, 0 } } }, { x1, y0, 0, 1, colour, 0, { { uv[2], uv[1] }, { 0, 0 } } },
                             { x1, y1, 0, 1, colour, 0, { { uv[2], uv[3] }, { 0, 0 } } }, { x0, y1, 0, 1, colour, 0, { { uv[0], uv[3] }, { 0, 0 } } } };
    memcpy(v, quad, sizeof(quad));
    c->state.vertexProgram = render::VpFixedScreen;
    c->state.fragmentProgram = texture ? render::FpFixedTexture : render::FpFixedColor;
    c->state.layout = s_layoutBase;
    c->state.primitive = render::PrimitiveFan;
    c->state.depthEnable = 1;
    c->state.depthFunc = CmpAlways;
    c->state.blendEnable = blend ? 1 : 0;
    c->state.srcBlend = BlendSrcAlpha;
    c->state.dstBlend = BlendInvSrcAlpha;
    if (texture)
    {
        c->state.textures[0] = texture;
        c->state.samplers[0] = render::Sampler{ render::AddressClamp, render::AddressClamp, 0, render::MipNone };
        texture->lastUse = s_target->index;
    }
    c->vertexConstants = constants;
    c->fragmentConstants = s_fragmentConstants[0];
    c->vertices = v;
    c->count = c->vertexCount = 4;
    return true;
}

// The pictures of a loading screen make a page of 640x480. In a mode of the size of a race the game puts it in the middle, at its
// own size, and on a mode change it lays a new one over the old one. So the page is the last picture of that size: it is shown
// as large as the display's height allows, in either mode, and of the pictures only what lies on it, as on the screen of the
// original. Beside it the display has the colour of the page's left and right end, as the menus have their background there.
// Without a page, the game's whole picture is shown.
void emitPictures(uint32_t mode)
{
    const Picture* page = nullptr;
    for (const Picture* p : s_pictures)
        if (p->mode == mode && p->right - p->left >= 640 && p->bottom - p->top >= 480 && p->image && p->image->storage)
            page = p;
    const float left = page ? float(page->left) : 0.0f, top = page ? float(page->top) : 0.0f;
    const float right = page ? float(page->right) : float(s_width), bottom = page ? float(page->bottom) : float(s_height);
    const float scale = std::min(Wide / (right - left), High / (bottom - top));
    const Canvas shown = { scale, scale, (Wide - (right - left) * scale) * 0.5f - left * scale, (High - (bottom - top) * scale) * 0.5f - top * scale };
    uint32_t constants = render::NoConstants;
    if (page && (right - left) * scale < Wide - 0.5f)
    {
        if ((constants = vertexConstants(shown, false)) == render::NoConstants)
            return;
        const float beside = Wide / scale, none[4] = {};
        emitQuad(constants, left - 0.5f - beside, top - 0.5f, left - 0.5f, bottom - 0.5f, nullptr, none, page->image->sides[0], false);
        emitQuad(constants, right - 0.5f, top - 0.5f, right - 0.5f + beside, bottom - 0.5f, nullptr, none, page->image->sides[1], false);
    }
    for (const Picture* p : s_pictures)
    {
        if (p->mode != mode || p->right <= p->left || p->bottom <= p->top || !p->image || !p->image->storage)
            continue;
        const float x0 = std::max(float(p->left), left), x1 = std::min(float(p->right), right);
        const float y0 = std::max(float(p->top), top), y1 = std::min(float(p->bottom), bottom);
        if (x1 <= x0 || y1 <= y0)
            continue;
        if (constants == render::NoConstants && (constants = vertexConstants(shown, false)) == render::NoConstants)
            return;
        render::TextureStorage* storage = p->image->storage;
        const float w = storage->desc.width, h = storage->desc.height;
        const float uv[4] = { (x0 - p->left) / w, (y0 - p->top) / h, (x1 - p->left) / w, (y1 - p->top) / h };
        if (!emitQuad(constants, x0 - 0.5f, y0 - 0.5f, x1 - 0.5f, y1 - 0.5f, storage, uv, 0xffffffff, p->image->keyed))
            return;
    }
}

void submit(uint32_t inputUs, uint32_t showAt)
{
    s_lastTriangles = s_triangleCount;
    s_lastDraws = s_drawCount;
    s_target->inputUs = inputUs;
    s_target->showAt = showAt;
    gpu().submitFrame(s_target, s_vsync ? 1 : 0);
}

// ---- The helper ----------------------------------------------------------------------------------------------------
//
// s_noted draws are ready for it and s_taken of them done; s_asked scenes have ended and s_ended of them been handed over. This
// work is done in the order it came by whoever holds s_working: the helper, or the game's thread when it would have to wait.
// So textures, pictures and the frame are the game thread's again after settleAll().

struct End { bool show; uint32_t mode, inputUs, showAt; } s_end;        // of the scene that has ended last
std::atomic<uint32_t> s_noted{0}, s_taken{0}, s_asked{0}, s_ended{0}, s_working{0}, s_helperSleeps{0};
pf::Semaphore* s_wake;
uint32_t s_helperUs, s_settleUs;                        // for the log: time the work took, time the game has waited for it

void take(Draw& d, uint32_t number);

void endScene()
{
    emitScene();
    emitPictures(s_end.mode);
    if (s_end.show)
        submit(s_end.inputUs, s_end.showAt);
}

bool work()                                             // false: the other thread is at it
{
    if (s_working.exchange(1, std::memory_order_acquire))
        return false;
    const uint32_t start = pf::perf::now();
    for (;;)
    {
        const uint32_t next = s_taken.load(std::memory_order_relaxed);
        const bool ended = s_asked.load() != s_ended.load();            // read first: the draws of a scene are noted before its end
        if (next != s_noted.load())
        {
            const bool mesh = s_draws[next].mesh != nullptr;
            take(s_draws[next], next);
            if (mesh)
                sc76::native::drawn();
            s_taken.store(next + 1);
        }
        else if (ended)
        {
            endScene();
            s_ended.fetch_add(1);
        }
        else
            break;
    }
    s_helperUs += pf::perf::now() - start;
    s_working.store(0, std::memory_order_release);
    return true;
}

inline bool nothingToDo()                           { return s_taken.load() == s_noted.load() && s_ended.load() == s_asked.load(); }

uint32_t s_fpscr;                                       // how the game's thread calculates

int s_helperThread = -1;                                // for the watchdog

int helperEntry(void*)
{
    s_helperThread = pf::Thread::currentId();
    asm volatile("vmsr fpscr, %0" : : "r"(s_fpscr));
    for (;;)
    {
        if (nothingToDo())
        {
            s_helperSleeps.store(1);
            if (nothingToDo() || !s_helperSleeps.exchange(0))       // not asleep after all, unless it has been woken already
                s_wake->wait();
        }
        if (!work())
            pf::sleepUs(100);
    }
    return 0;
}

// The rest is for the game's thread.

void publish()
{
    if (s_noted.load(std::memory_order_relaxed) != s_draws.count)
        s_noted.store(s_draws.count);
    if (s_helperSleeps.load() && s_helperSleeps.exchange(0))
        s_wake->post();
}

template<class Done> void waitFor(const Done& done)
{
    if (done())
        return;
    const uint32_t start = pf::perf::now();
    for (uint32_t turn = 1; !done(); ++turn)
        if (!work() && turn % 64 == 0)
            pf::sleepUs(20);
    s_settleUs += pf::perf::now() - start;
}

void settleEnd()                                    { waitFor([] { return s_ended.load() == s_asked.load(); }); }

void settleAll()
{
    if (s_noted.load(std::memory_order_relaxed) == s_draws.count && nothingToDo())
        return;
    publish();
    waitFor(nothingToDo);
}

void forgetDraws()                                      // settled
{
    while (s_working.exchange(1, std::memory_order_acquire))
        pf::sleepUs(20);
    s_draws.count = 0;
    s_noted.store(0);
    s_taken.store(0);
    s_groups.clear();
    s_margins.clear();
    s_spots.count = 0;
    s_corners.count = 0;
    s_verticesUsed = s_indicesUsed = s_leftAt = 0;
    s_working.store(0, std::memory_order_release);
}

void changeHalf()                                       // s_leftAt draws are taken
{
    s_half ^= 1;
    s_verticesUsed = s_indicesUsed = 0;
    s_leftAt = s_draws.count;
}

// Room for a draw of this size.
void makeRoom(uint32_t vertices, uint32_t indices)
{
    if (s_verticesUsed + vertices <= HalfVertices && s_indicesUsed + indices <= HalfIndices)
        return;
    publish();
    waitFor([] { return s_taken.load() >= s_leftAt; });
    changeHalf();
}

inline reg32 vertexRoom()                           { return s_vertexPool + (s_half * HalfVertices + s_verticesUsed) * sizeof(Vertex); }
inline reg32 indexRoom()                            { return s_indexPool + (s_half * HalfIndices + s_indicesUsed) * 2; }

// ---- Showing -------------------------------------------------------------------------------------------------------

uint32_t s_shown = 0, s_waitedUs = 0;       // since the last call of shown()

void countPicture()
{
    const uint32_t now = pf::ticksMs();
    ++s_shown;
    ++s_frames;
    ++s_fpsFrames;
    if (now - s_fpsTime < 1000)
        return;
    s_fps = s_fpsFrames * 1000.0f / (now - s_fpsTime);
    static uint32_t s_reports = 0, s_pictures = 0;
    s_pictures += s_fpsFrames;
    if (s_reports++ % 10 == 0)
    {
        // One second, then everything since the last line: the time for a picture, how often the rhythm had to give way (pace.cpp)
        // and pictures that missed their time on the display.
        uint32_t delay = 0, longest = 0;
        gpu().inputDelay(&delay, &longest);
        const port::pace::Report pace = port::pace::report();
        pf::logInfo("did3d: %.1f fps, %u triangles in %u draws, %u textures of %u KB; game %.1f ms (longest %.0f), helper %.1f, waited for it %.1f, "
                    "for the GPU %.1f; %u delayed, %u caught up, %u late, %u repeated of %u; input to picture %.0f ms (longest %.0f)", double(s_fps), unsigned(s_lastTriangles),
                    unsigned(s_lastDraws), unsigned(s_textures.size()), unsigned(s_textureBytes / 1024), pace.averageUs / 1000.0, pace.longestUs / 1000.0,
                    s_helperUs / 1000.0 / s_pictures, s_settleUs / 1000.0 / s_pictures, s_gpuUs / 1000.0 / s_pictures, unsigned(pace.delayed), unsigned(pace.caughtUp),
                    unsigned(gpu().latePictures()), unsigned(gpu().repeatedPictures()), unsigned(pace.pictures), delay / 1000.0, longest / 1000.0);
        s_helperUs = s_settleUs = s_gpuUs = s_pictures = 0;
    }
    s_fpsFrames = 0;
    s_fpsTime = now;
}

// The scene of a picture has ended: waits until it is time for the next one, and reads the pad for it.
void presented(App* app, CPU& cpu)
{
    s_frame = nullptr;
    if (port::recording())
    {
        settleAll();
        port::recordPicture();
    }
    app->unlockContext(cpu);
    const uint32_t before = pf::ticksUsLow();
    port::pace::wait();
    waitFor([] { return s_taken.load() == s_noted.load(); });      // the game is about to change what its meshes are made of
    s_waitedUs += pf::ticksUsLow() - before;
    app->lockContext(cpu);
    win32::Input::update();
    countPicture();
}

// Mode 1 shows the pictures whenever one of them changes. But the display takes only one a period, and the game removes about a
// dozen one by one when it has loaded a track: what takes something away is shown together with the next picture, or when the
// game looks for messages (showChanges).
bool s_changed = false;

// The GPU's programs for the kinds of draws (see emit) are made at their first use, which takes a moment. So the first picture
// uses all of them, for triangles without size.
void useAllPrograms()
{
    static Texture s_plain, s_alpha;                    // without pixels: black
    s_plain.levels = s_alpha.levels = 1;
    s_alpha.alpha = true;
    Vertex* v = static_cast<Vertex*>(render::allocateVertices(*s_target, 3 * sizeof(Vertex)));
    if (!v)
        return;
    const Vertex corner = { -10.0f, -10.0f, 0.5f, 1.0f, 0, 0, { { 0, 0 }, { 0, 0 } } };
    for (int i = 0; i < 3; ++i)
        memcpy(v + i, &corner, sizeof(corner));
    Draw d;
    zero(d);
    d.type = 1;
    d.added = true;
    d.vertices = v;
    d.vertexCount = 3;
    d.states.depthFunc = CmpLessEqual;
    d.states.cull = 1;
    for (int kind = 0; kind < 12; ++kind)
    {
        d.blend = kind & 1;
        d.textureCount = uint8_t(kind / 4);
        d.texture[0] = &s_plain;
        d.texture[1] = kind & 2 ? &s_alpha : &s_plain;
        d.operation[1] = 1;
        emit(d, nullptr, 3, render::PrimitiveTriangles);
    }
    clear(true, true);                                  // two more: with and without the colour
    clear(false, true);
}

void showPictures(App* app, CPU& cpu)
{
    s_changed = false;
    if (s_mode != 1 || s_sceneOpen)
        return;
    settleAll();
    openFrame(app, cpu);
    static bool s_first = true;
    if (s_first)
        useAllPrograms();
    s_first = false;
    clear(true, false);
    emitPictures(s_mode);
    if (port::recording())
        port::recordPicture();
    submit(port::takeInputTime(), 0);
    s_frame = nullptr;
    port::pace::stop();
    app->unlockContext(cpu);
    const uint32_t before = pf::ticksUsLow();
    gpu().limitFramesAhead(1);
    s_waitedUs += pf::ticksUsLow() - before;
    app->lockContext(cpu);
    win32::Input::update();
    countPicture();
}

// ---- Scenes and draws ----------------------------------------------------------------------------------------------

// BeginScene(driver, flags): 1 clear the colour, 2 clear the depth, 4 show the frame at EndScene.
void BeginScene(App* app, CPU& cpu)
{
    ++s_scenes;
    win32::hidePointer(app);
    s_sceneFlags = arg(cpu, 2);
    settleAll();
    destroyUnloaded();
    s_sceneOpen = true;
    s_drawOpen = false;
    forgetDraws();
    s_layers.clear();
    if (!s_hidden)
    {
        openFrame(app, cpu);
        clear((s_sceneFlags & 1) || !s_frame->drawCount, (s_sceneFlags & 2) != 0);
    }
    ret(cpu, 1);
}

void EndScene(App* app, CPU& cpu)
{
    if (!s_sceneOpen)
        return ret(cpu, 0);
    s_sceneOpen = false;
    if (s_hidden)
    {
        if ((s_sceneFlags & 4) && port::recording())    // the clock of a test goes on as if it had been shown
        {
            port::recordHidden();
            win32::Input::update();
        }
    }
    else if (s_frame)
    {
        const bool show = (s_sceneFlags & 4) != 0;
        s_end = End{ show, s_mode, show ? port::takeInputTime() : 0, show ? port::pace::showAt() : 0 };
        publish();
        s_asked.fetch_add(1);
        publish();
        if (show)
            presented(app, cpu);
    }
    ret(cpu, 1);
}

// The pointers a draw is written through: 0 blended, 1 vertices, then address and stride of position, 1/w, diffuse,
// specular, two texture coordinates (addresses, then strides), index count and address.
void writeStream(reg32* out, uint32_t first, uint32_t vertices, uint32_t indices)
{
    const reg32 base = vertexRoom() + first * sizeof(Vertex);
    for (int i = 0; i < 16; i += 4)
        vst1q_u32(out + i, vdupq_n_u32(0));
    out[16] = out[17] = 0;
    out[0] = s_draw.blend;
    out[1] = vertices;
    const uint32_t offsets[4] = { offsetof(Vertex, x), offsetof(Vertex, rhw), offsetof(Vertex, diffuse), offsetof(Vertex, specular) };
    for (int i = 0; i < 4; ++i)
    {
        out[2 + 2 * i] = base + offsets[i];
        out[3 + 2 * i] = sizeof(Vertex);
    }
    for (int i = 0; i < s_draw.textureCount; ++i)
    {
        out[10 + i] = base + offsetof(Vertex, uv) + 8 * i;
        out[12 + i] = sizeof(Vertex);
    }
    out[14] = indices;
    out[15] = indices ? s_draw.sourceIndices : 0;
}

// Description: 1 type (0x10000 indexed), 2 layer, 3 alpha, 4 texture count, 5 textures, 7 stage operations, 9 vertex
// count, 10 index count.
bool openDraw(const reg32* d, uint32_t indices)
{
    if (s_drawOpen || !s_sceneOpen)
        return false;
    zero(s_draw);
    s_draw.type = uint8_t(d[1] & 0xffff);
    s_draw.layer = d[2];
    s_draw.textureCount = uint8_t(std::min<reg32>(d[4], 2));
    if (d[4] > 2)
        LOG_ONCE("did3d: a draw with %u textures", unsigned(d[4]));
    bool alpha = s_draw.textureCount != 0;
    for (int i = 0; i < s_draw.textureCount; ++i)
    {
        s_draw.texture[i] = object<Texture>(d[5 + i], MagicTexture);
        s_draw.operation[i] = uint8_t(d[7 + i]);
        alpha = alpha && s_draw.texture[i] && s_draw.texture[i]->alpha;
    }
    s_draw.blend = d[3] != 0xff || alpha;
    s_reserved = d[9];
    s_used = 0;
    if (s_reserved > MaxVertices || indices > MaxIndices || s_draw.type < 1 || s_draw.type > 3)
    {
        LOG_ONCE("did3d: a draw of type %u with %u vertices and %u indices refused", s_draw.type, unsigned(s_reserved), unsigned(indices));
        return false;
    }
    makeRoom(s_reserved, indices);
    s_draw.indexCount = indices;
    s_draw.sourceIndices = indexRoom();
    s_drawOpen = true;
    return true;
}

void DrawPrimitiveBegin(App*, CPU& cpu)
{
    const reg32* d = guest<reg32>(arg(cpu, 2));
    if (!openDraw(d, d[1] & 0x10000 ? d[10] : 0))
        return ret(cpu, 0);
    writeStream(guest<reg32>(arg(cpu, 3)), 0, s_reserved, s_draw.indexCount);
    ret(cpu, 1);
}

// DrawPrimitiveContinue(driver, request (1: vertices), used so far, out): more vertices behind the used ones.
void DrawPrimitiveContinue(App*, CPU& cpu)
{
    const uint32_t more = guest<reg32>(arg(cpu, 2))[1];
    const uint32_t used = arg(cpu, 3);
    if (!s_drawOpen || s_used + used + more > MaxVertices)
        return ret(cpu, 0);
    s_used += used;
    s_reserved = more;
    if (s_verticesUsed + s_used + more > HalfVertices)          // the draw goes on in the other half
    {
        const reg32 from = vertexRoom();
        makeRoom(HalfVertices, 0);
        s_leftAt = s_draws.count + 1;                           // its indices stay
        memcpy(guest<Vertex>(vertexRoom()), guest<Vertex>(from), s_used * sizeof(Vertex));
    }
    writeStream(guest<reg32>(arg(cpu, 4)), s_used, more, 0);
    ret(cpu, 1);
}

// Two vertices on their way to the GPU. The fog factor f (0..255, as 0..256) is in the specular colour's alpha:
//   diffuse  = diffuse * f                     (its alpha stays)
//   specular = specular * f + fog * (1 - f)    (what pass 3 adds), with the alpha of the diffuse colour
struct Conversion
{
    uint8x8_t   spread = vcreate_u8(0x0707070703030303ull);
    uint8x8_t   alpha = vcreate_u8(0xff000000ff000000ull);
    uint8x8_t   fogColour;
    uint16x8_t  alphaWide = vreinterpretq_u16_u64(vdupq_n_u64(0xffff000000000000ull));
    uint16x8_t  one = vdupq_n_u16(256);
    uint32x4_t  position = vcombine_u32(vdup_n_u32(0xffffffff), vcreate_u32(0x00000000ffffffffull));
    uint8x8_t   added = vdup_n_u8(0);               // of all vertices
    explicit Conversion(uint32_t fog) : fogColour(vreinterpret_u8_u32(vdup_n_u32(fog & 0xffffff))) {}
};

template<bool Fog, bool Blend> inline __attribute__((always_inline)) void convertVertices(Conversion& c, const Vertex* a, const Vertex* b, Vertex* p, Vertex* q, Spot* spots)
{
    const float32x4_t ones = vdupq_n_f32(1.0f), zero = vdupq_n_f32(0.0f);
    float32x4_t pa = vld1q_f32(&a->x), pb = vld1q_f32(&b->x);
    const uint32x2x2_t colours = vtrn_u32(vld1_u32(&a->diffuse), vld1_u32(&b->diffuse));
    uint8x8_t diffuse = vreinterpret_u8_u32(colours.val[0]), specular = vreinterpret_u8_u32(colours.val[1]);
    if (Fog)
    {
        const uint8x8_t f8 = vtbl1_u8(specular, c.spread);
        uint16x8_t f = vmovl_u8(f8), g = vmovl_u8(vmvn_u8(f8));
        f = vsraq_n_u16(f, f, 7);
        g = vsraq_n_u16(g, g, 7);
        diffuse = vshrn_n_u16(vmulq_u16(vmovl_u8(diffuse), vbslq_u16(c.alphaWide, c.one, f)), 8);
        specular = vadd_u8(vshrn_n_u16(vmulq_u16(vmovl_u8(specular), f), 8), vshrn_n_u16(vmulq_u16(vmovl_u8(c.fogColour), g), 8));
    }
    specular = vbic_u8(specular, c.alpha);
    c.added = vorr_u8(c.added, specular);
    specular = vorr_u8(specular, vand_u8(diffuse, c.alpha));
    const uint32x2x2_t done = vtrn_u32(vreinterpret_u32_u8(diffuse), vreinterpret_u32_u8(specular));
    pa = vbslq_f32(vorrq_u32(less(zero, pa), c.position), pa, ones);       // 1/w is positive, or 1
    pb = vbslq_f32(vorrq_u32(less(zero, pb), c.position), pb, ones);
    const float32x4_t ta = vld1q_f32(a->uv[0]), tb = vld1q_f32(b->uv[0]);
    if (Blend)
    {
        vst1_f32(&spots[0].x, vget_low_f32(pa));
        vst1q_lane_f32(&spots[0].z, pa, 2);
        vst1_f32(&spots[1].x, vget_low_f32(pb));
        vst1q_lane_f32(&spots[1].z, pb, 2);
    }
    vst1q_f32(&p->x, pa);
    vst1_u32(&p->diffuse, done.val[0]);
    vst1q_f32(p->uv[0], ta);
    vst1q_f32(&q->x, pb);
    vst1_u32(&q->diffuse, done.val[1]);
    vst1q_f32(q->uv[0], tb);
}

template<bool Fog, bool Blend> void convertVertices(Conversion& state, const Vertex* in, Vertex* out, uint32_t count, Spot* spots)
{
    Conversion c = state;
    uint32_t i = 0;
    for (; i + 2 <= count; i += 2)
    {
        __builtin_prefetch(in + i + 4);
        convertVertices<Fog, Blend>(c, in + i, in + i + 1, out + i, out + i + 1, spots + i);
    }
    if (i < count)
    {
        Vertex spare;
        convertVertices<Fog, Blend>(c, in + i, in + i, out + i, &spare, spots + i);
    }
    state = c;
}

// Beside a menu, which is narrower than the display: every edge of a triangle that lies at the left or right end of the menu
// becomes a rectangle from there to the end of the display. It has the colours and the texture of the edge, so the white of the
// menus and the stripes at their lower end go on. Blended draws are pictures and writing, and stay as they are unless they cover
// the whole width.
void addMargin(Draw& d, const Vertex* in, const uint16_t* indices)
{
    struct Edge { uint16_t a, b, c; float end; };
    static std::vector<Edge> s_edges;
    const Canvas c = canvas(Whole);
    const float beside = c.left / c.scaleX + 1.0f, first = 0.75f, last = s_width - 1.25f;
    const uint32_t corners = indices ? d.indexCount : d.vertexCount;
    const auto corner = [&](uint32_t i) { return indices ? indices[i] : uint16_t(i); };
    bool atFirst = false, atLast = false;
    s_edges.clear();
    for (uint32_t i = 0; i + 2 < corners; i += d.type == 1 ? 3 : 1)
    {
        const bool odd = d.type == 2 && (i & 1);
        const uint16_t t[3] = { corner(d.type == 3 ? 0 : i), corner(i + (odd ? 2 : 1)), corner(i + (odd ? 1 : 2)) };
        for (int k = 0; k < 3; ++k)
        {
            const uint16_t p = t[k], q = t[(k + 1) % 3], r = t[(k + 2) % 3];
            const bool left = in[p].x <= first && in[q].x <= first && in[r].x > first, right = in[p].x >= last && in[q].x >= last && in[r].x < last;
            if ((!left && !right) || in[p].y == in[q].y)
                continue;
            s_edges.push_back(Edge{ p, q, r, left ? -beside : s_width + beside });
            atFirst |= left, atLast |= right;
        }
    }
    const uint32_t count = uint32_t(s_edges.size());
    if (!count || count > 1000 || (d.blend && !(atFirst && atLast)))
        return;
    Vertex* v = static_cast<Vertex*>(render::allocateVertices(*s_target, count * 4 * sizeof(Vertex)));
    uint16_t* list = static_cast<uint16_t*>(render::allocateVertices(*s_target, count * 6 * 2));
    if (!v || !list)
        return;
    s_margins.push_back(Margin{ v, list, count * 4, count * 6 });
    d.margin = uint32_t(s_margins.size());
    uint16_t number = 0;
    for (const Edge& e : s_edges)
    {
        Vertex near[2] = { d.vertices[e.b], d.vertices[e.a] };          // the other way round: so it faces the same side
        // Half a texel inwards, where the texture does not mix with its other end.
        const float along = (in[e.c].y - in[e.a].y) / (in[e.b].y - in[e.a].y);
        for (int stage = 0; stage < d.textureCount; ++stage)
            for (int axis = 0; axis < 2 && d.texture[stage]; ++axis)
            {
                const float inner = in[e.c].uv[stage][axis] - (in[e.a].uv[stage][axis] + along * (in[e.b].uv[stage][axis] - in[e.a].uv[stage][axis]));
                const float half = 0.5f / (axis ? d.texture[stage]->height : d.texture[stage]->width);
                for (Vertex& n : near)
                    n.uv[stage][axis] += inner > half ? half : inner < -half ? -half : 0.0f;
            }
        Vertex far[2] = { near[1], near[0] };
        far[0].x = far[1].x = e.end;
        memcpy(v, near, sizeof(near));
        memcpy(v + 2, far, sizeof(far));
        const uint16_t two[6] = { number, uint16_t(number + 1), uint16_t(number + 2), number, uint16_t(number + 2), uint16_t(number + 3) };
        memcpy(list, two, sizeof(two));
        v += 4, list += 6, number += 4;
    }
}

void logDraw(const Draw& d, uint32_t number, const Vertex* in)
{
    const Vertex& v = in[0];
    float box[4] = { v.x, v.y, v.x, v.y };
    for (uint32_t i = 0; i < d.vertexCount; ++i)
    {
        box[0] = std::min(box[0], in[i].x), box[1] = std::min(box[1], in[i].y);
        box[2] = std::max(box[2], in[i].x), box[3] = std::max(box[3], in[i].y);
    }
    pf::logInfo("dump: box %.0f %.0f %.0f %.0f", double(box[0]), double(box[1]), double(box[2]), double(box[3]));
    pf::logInfo("dump: %u type %u layer %u blend %u textures %u (%ux%u a%d l%u, op %u %u) v %u i %u func %u cull %u fog %u lin %u addr %u%u "
                "xyz %.1f %.1f %.5f rhw %.5f dif %08x spec %08x uv %.3f %.3f%s", unsigned(number), d.type, unsigned(d.layer), d.blend,
                d.textureCount, d.texture[0] ? d.texture[0]->width : 0, d.texture[0] ? d.texture[0]->height : 0,
                d.texture[0] && d.texture[0]->alpha, d.texture[0] ? d.texture[0]->levels : 0, d.operation[0], d.operation[1],
                unsigned(d.vertexCount), unsigned(d.indexCount), unsigned(d.states.depthFunc), unsigned(d.states.cull), unsigned(d.states.fog),
                unsigned(d.states.linear), unsigned(d.states.address[0][0]), unsigned(d.states.address[1][0]), double(v.x), double(v.y),
                double(v.z), double(v.rhw), unsigned(v.diffuse), unsigned(v.specular), double(v.uv[0][0]), double(v.uv[0][1]),
                d.added ? " added" : "");
    if (d.layer >= FirstInstrument && d.vertexCount <= 8 && d.vertices)     // small instruments: every corner, as drawn
        for (uint32_t i = 0; i < d.vertexCount; ++i)
            pf::logInfo("dump:   %u: %.2f %.2f rhw %.5f uv %.4f %.4f", unsigned(i), double(d.vertices[i].x), double(d.vertices[i].y),
                        double(d.vertices[i].rhw), double(d.vertices[i].uv[0][0]), double(d.vertices[i].uv[0][1]));
}

// The helper's part of a draw: what the game wrote goes into the frame's arena, the specular colour as the colour added by pass 3.
void take(Draw& d, uint32_t number)
{
    const Vertex* in = guest<Vertex>(d.source);
    const uint16_t* indices = d.indexCount ? guest<uint16_t>(d.sourceIndices) : nullptr;
    if (d.mesh)
    {
        const sc76::native::Drawn made = sc76::native::draw(*d.mesh);
        in = made.vertices, indices = made.indices;
        d.vertexCount = made.vertexCount, d.indexCount = made.indexCount;
        if (d.indexCount < 3)
            return;                                             // nothing of it is in view
    }
    Vertex* const out = static_cast<Vertex*>(render::allocateVertices(*s_target, d.vertexCount * sizeof(Vertex)));
    uint16_t* const list = indices ? static_cast<uint16_t*>(render::allocateVertices(*s_target, d.indexCount * 2)) : nullptr;
    if (!out || (indices && !list))
    {
        LOG_ONCE("did3d: vertex arena of a frame full");
        return;
    }
    d.vertices = out;
    d.indices = list;
    if (indices)
        memcpy(list, indices, d.indexCount * 2);
    Conversion c(d.fogColour);
    if (d.blend)
    {
        if (indices)
        {
            d.firstCorner = s_corners.count;
            memcpy(s_corners.add(d.indexCount), indices, d.indexCount * 2);
        }
        d.firstSpot = s_spots.count;
        Spot* const spots = s_spots.add(d.vertexCount + 1);     // one more: they are written in pairs
        d.states.fog ? convertVertices<true, true>(c, in, out, d.vertexCount, spots) : convertVertices<false, true>(c, in, out, d.vertexCount, spots);
    }
    else
        d.states.fog ? convertVertices<true, false>(c, in, out, d.vertexCount, nullptr) : convertVertices<false, false>(c, in, out, d.vertexCount, nullptr);
    d.added = vget_lane_u64(vreinterpret_u64_u8(c.added), 0) != 0;
    if (narrow())
        addMargin(d, in, indices);
    else if (d.layer >= FirstInstrument)
    {
        d.place = placeOf(d.layer, in, d.vertexCount);
        if (d.layer == Needle && d.place != Whole && d.texture[0] && d.texture[0]->width == 64 && d.texture[0]->height == 64)
            straightenNeedle(out, d.vertexCount);
    }
    if (port::recording())
        port::recordDraw(&out->x, d.vertexCount, sizeof(Vertex) / 4, d.type, d.textureCount, indices, d.indexCount);
    if (s_dumping)
        logDraw(d, number, in);
    group(number);
}

Draw& addDraw()
{
    if (s_draws.count == s_draws.capacity)
        settleAll();                                            // they are about to move
    Draw& d = *s_draws.add(1);
    d = s_draw;
    d.states = s_states;
    d.fogColour = s_fogColor;
    return d;
}

void tellHelper(uint32_t work)                                  // of the last draw, about the number of its vertices
{
    static uint32_t s_waiting = 0;
    static const bool s_late = pf::Config::getBool("late", false);      // tests (fastmesh.cpp)
    s_waiting += work;
    if ((s_waiting < Batch && s_draws.count > 1) || s_late)
        return;
    s_waiting = 0;
    publish();
    if (s_verticesUsed >= Batch && s_taken.load() >= s_leftAt)
        changeHalf();
    if (port::recording())
        settleAll();                                            // everything in one order
}

// A draw is complete. The helper does the rest of it.
void closeDraw(uint32_t vertices, uint32_t indices)
{
    s_drawOpen = false;
    const bool indexed = s_draw.indexCount != 0;
    if (!s_frame || s_hidden || vertices < 3 || vertices > MaxVertices || (indexed && (indices < 3 || indices > MaxIndices)))
        return;
    Draw& d = addDraw();
    d.source = vertexRoom();
    d.vertexCount = vertices;
    d.indexCount = indexed ? indices : 0;
    s_verticesUsed += vertices;
    s_indicesUsed += (d.indexCount + 1) & ~1u;
    tellHelper(vertices + 30);
}

// DrawPrimitiveEnd(driver, stream, bounds, vertices, indices): counts written since Begin or the last Continue.
void DrawPrimitiveEnd(App*, CPU& cpu)
{
    if (!s_drawOpen)
        return ret(cpu, 0);
    closeDraw(s_used + arg(cpu, 4), arg(cpu, 5));
    ret(cpu, 1);
}

// ---- Driver and device ---------------------------------------------------------------------------------------------

void GetDriverName(App*, CPU& cpu)
{
    if (arg(cpu, 2) < 4)
        return ret(cpu, 0);
    memcpy(guest<char>(arg(cpu, 1)), "D3D", 4);
    ret(cpu, 1);
}

// The device the game chooses from: a name, texture memory and a list of display modes. The game knows 16-bit modes of
// 640x480, 800x600, 1024x768 and 1280x1024 (table at 0x4bc140 of HotChix2.exe).
struct Mode { uint32_t w, h; };
const Mode s_modes[] = { { 640, 480 }, { 800, 600 }, { 960, 544 } };

void EnumerateDevices(App* app, CPU& cpu)
{
    const reg32 callback = arg(cpu, 2), context1 = arg(cpu, 3), context2 = arg(cpu, 4);
    static reg32 s_info = 0;
    if (!s_info)
    {
        const uint32_t count = sizeof(s_modes) / sizeof(s_modes[0]);
        s_info = win32::heap::allocate(0x11c + count * 24, true);
        reg32* info = guest<reg32>(s_info);
        info[0] = 0;                // device number
        info[1] = 1;                // hardware
        info[2] = VideoMemory;
        strcpy(guest<char>(s_info + 0xc), "display");
        info[0x114 / 4] = count;
        info[0x118 / 4] = s_info + 0x11c;
        for (uint32_t i = 0; i < count; ++i)
        {
            reg32* mode = info + 0x11c / 4 + i * 6;
            mode[0] = 0xb;
            mode[1] = s_modes[i].w;
            mode[2] = s_modes[i].h;
            mode[4] = 16;
            mode[5] = VideoMemory;  // left for textures
        }
    }
    const reg32 esp = cpu.esp;
    cpu.esp -= 16;
    app->getMemory<reg32>(cpu.esp) = 0;
    app->getMemory<reg32>(cpu.esp + 4) = s_info;
    app->getMemory<reg32>(cpu.esp + 8) = context1;
    app->getMemory<reg32>(cpu.esp + 12) = context2;
    app->dynamic_call(callback, cpu);
    const reg32 result = cpu.eax;
    cpu.esp = esp;
    ret(cpu, result == 3 ? 0 : 1);
}

void StartDriver(App*, CPU& cpu)
{
    if (!s_driver)
    {
        s_driver = newHandle(MagicDriver, 0x100, nullptr);
        s_vertexPool = win32::heap::allocate(2 * HalfVertices * sizeof(Vertex), true);
        s_indexPool = win32::heap::allocate(2 * HalfIndices * 2, true);
        // As much as a track needs, so that nothing has to grow during a race.
        s_draws.reserve(4096);
        s_spots.reserve(60000);
        s_corners.reserve(60000);
        s_list.reserve(60000);
        s_boxes.reserve(60000);
        s_groups.reserve(256);
        s_triangles.reserve(20000);
        makeLayouts();
        s_dump = pf::Config::getInt("debug_frame_dump", 0);
        s_wake = new pf::Semaphore("drawing", 0, 1);
        asm volatile("vmrs %0, fpscr" : "=r"(s_fpscr));
        (new pf::Thread("drawing", &helperEntry, nullptr, pf::Thread::PriorityNormal, 64 * 1024, pf::cores::renderMask()))->start();
    }
    *guest<reg32>(arg(cpu, 1)) = s_driver;
    ret(cpu, s_driver && s_vertexPool && s_indexPool ? 1 : 0);
}

void resetStates()
{
    memset(&s_states, 0, sizeof(s_states));
    s_states.factor = 0x7f7f7f7f;
    s_states.depthFunc = CmpLessEqual;
    s_states.cull = 2;
    for (auto& axis : s_states.address)
        axis[0] = axis[1] = 1;
    s_states.linear = 1;
}

void closeFrame()                                       // a frame whose last scene was not to be shown
{
    settleAll();
    if (s_frame)
        submit(port::takeInputTime(), 0);
    s_frame = nullptr;
}

bool setMode(uint32_t width, uint32_t height)
{
    if (width < 64 || height < 64 || width > pf::gxm::MaxWindowWidth || height > pf::gxm::MaxWindowHeight)
        return false;
    closeFrame();
    s_width = width;
    s_height = height;
    pf::logInfo("did3d: mode %ux%u", unsigned(width), unsigned(height));
    return true;
}

// Parameters: 0 which of the others are given, 1 flags, 2 window, 3 bits, 4 width, 5 height.
void StartDevice(App*, CPU& cpu)
{
    const reg32* p = guest<reg32>(arg(cpu, 2));
    pf::logInfo("did3d: StartDevice flags 0x%x 0x%x, %u bits, %ux%u", unsigned(p[0]), unsigned(p[1]), unsigned(p[3]), unsigned(p[4]), unsigned(p[5]));
    resetStates();
    s_mode = 2;
    s_bits = p[3];
    const bool sized = (p[0] & 0x18) == 0x18;
    ret(cpu, setMode(sized ? p[4] : 640, sized ? p[5] : 480) ? 1 : 0);
}

void StopDevice(App*, CPU& cpu)
{
    pf::logInfo("did3d: StopDevice");
    closeFrame();
    ret(cpu, 1);
}

void StopDriver(App*, CPU& cpu)
{
    *guest<reg32>(arg(cpu, 1)) = 0;
    ret(cpu, 1);
}

void SetBackdrop(App*, CPU& cpu)
{
    const reg32* d = guest<reg32>(arg(cpu, 2));
    if (d && (d[1] & 2))
        s_background = d[3] & 0xffffff;
    ret(cpu, 1);
}

void GetDriverCaps(App*, CPU& cpu)
{
    const reg32 id = arg(cpu, 2);
    reg32* a = guest<reg32>(arg(cpu, 3));
    reg32* b = guest<reg32>(arg(cpu, 4));
    switch (id)
    {
    case 1:         // texture sizes: smallest and largest width, then height; square only; powers of two only
        a[0] = 1;
        a[1] = MaxTextureSize;
        a[2] = 1;
        a[3] = MaxTextureSize;
        a[4] = 0;
        a[5] = 1;
        return ret(cpu, 1);
    case 2:
        if (a) *a = s_width;
        if (b) *b = s_height;
        return ret(cpu, 1);
    case 3:
        *a = 0;
        return ret(cpu, 1);
    case 4:
    case 5:
        *a = 1;
        return ret(cpu, 1);
    case 6:         // speed class of the card, 0 to 20
        *a = 13;
        return ret(cpu, 1);
    }
    ret(cpu, 0);
}

void GetState(App*, CPU& cpu)
{
    const reg32 id = arg(cpu, 2);
    reg32* a = guest<reg32>(arg(cpu, 3));
    reg32* b = guest<reg32>(arg(cpu, 4));
    switch (id)
    {
    case 2:
        memcpy(a, &s_formats[0], sizeof(PixelFormat));
        return ret(cpu, 1);
    case 4:
        *a = 2;
        return ret(cpu, 1);
    case 5:
        *a = s_fogColor;
        return ret(cpu, 1);
    case 6:
        if (a) memcpy(a, &s_fogStart, 4);
        if (b) memcpy(b, &s_fogEnd, 4);
        return ret(cpu, 1);
    case 7:
    case 8:
        *a = 0;
        return ret(cpu, 1);
    case 9:
        *a = s_mode;
        return ret(cpu, 1);
    case 10:        // statistics
        if (a[0] != 0x50)
            return ret(cpu, 0);
        memset(a + 1, 0, 0x4c);
        memcpy(a + 1, &s_fps, 4);
        memcpy(a + 2, &s_fps, 4);
        a[3] = s_lastTriangles;
        a[4] = s_lastDraws;
        a[0x10] = s_textures.size();
        a[0x12] = s_textureBytes;
        return ret(cpu, 1);
    case 0xb:
        a[0] = s_width;
        a[1] = s_height;
        return ret(cpu, 1);
    case 0xc:
        *a = VideoMemory;
        if (b) *b = VideoMemory - std::min<uint32_t>(s_textureBytes, VideoMemory);
        return ret(cpu, 1);
    case 0xd:
        *b = a[3];
        return ret(cpu, 1);
    case 0xe:
    {
        const Layer l = layerOf(*a);
        b[0] = l.sort;
        b[1] = l.order;
        return ret(cpu, 1);
    }
    case 0xf:
        *a = s_vsync;
        return ret(cpu, 1);
    }
    ret(cpu, 0);
}

void SetState(App*, CPU& cpu)
{
    const reg32 id = arg(cpu, 2);
    const reg32* a = guest<reg32>(arg(cpu, 3));
    const reg32* b = guest<reg32>(arg(cpu, 4));
    switch (id)
    {
    case 4:         // fill mode: always solid
        return ret(cpu, *a < 3);
    case 5:
        s_fogColor = *a & 0xffffff;
        return ret(cpu, 1);
    case 6:
        s_fogStart = asFloat(*a);
        s_fogEnd = asFloat(*b);
        return ret(cpu, s_fogStart >= 0.0f && s_fogStart < s_fogEnd && s_fogEnd <= 1.0f);
    case 7:
        return ret(cpu, *a != 1);
    case 8:
        return ret(cpu, 1);
    case 9:
        if (s_mode != *a)
            pf::logInfo("did3d: mode %u (%s)", unsigned(*a), *a == 1 ? "pictures" : "scenes");
        s_mode = *a;
        s_changed = true;
        return ret(cpu, 1);
    case 0xb:
        return ret(cpu, (a[0] == s_width && a[1] == s_height) || setMode(a[0], a[1]));
    case 0xe:
        settleEnd();
        for (Layer& l : s_layers)
        {
            if (l.id == *a)
            {
                l.sort = b[0];
                l.order = b[1];
                return ret(cpu, 1);
            }
        }
        s_layers.push_back(Layer{ *a, b[0], b[1] });
        return ret(cpu, 1);
    case 0xf:
        s_vsync = *a != 0;
        return ret(cpu, 1);
    }
    LOG_ONCE("did3d: SetState %u", unsigned(id));
    ret(cpu, 0);
}

const uint8_t s_compare[7] = { 0, CmpAlways, CmpLess, CmpLessEqual, CmpEqual, 7, 5 };
const uint8_t s_address[5] = { 0, 1, 3, 2, 4 };

void SetRenderState(App*, CPU& cpu)
{
    const reg32 id = arg(cpu, 2);
    const reg32 value = *guest<reg32>(arg(cpu, 3));
    const reg32* extra = guest<reg32>(arg(cpu, 4));
    switch (id)
    {
    case 1:
    {
        const float f = asFloat(value);
        if (!(f >= 0.0f && f <= 1.0f))
            return ret(cpu, 0);
        s_states.factor = uint32_t(f * 255.0f) * 0x01010101u;
        return ret(cpu, 1);
    }
    case 2:
        if (value < 1 || value > 6)
            return ret(cpu, 0);
        s_states.depthFunc = s_compare[value];
        return ret(cpu, 1);
    case 3:
        s_states.fog = value;
        return ret(cpu, 1);
    case 4:
        if (value < 1 || value > 3)
            return ret(cpu, 0);
        s_states.cull = value;
        return ret(cpu, 1);
    case 6:
    case 7:
        if (value > 1 || !extra || *extra < 1 || *extra > 4)
            return ret(cpu, 0);
        s_states.address[id - 6][value] = s_address[*extra];
        return ret(cpu, 1);
    case 9:
        s_states.linear = value;
        return ret(cpu, 1);
    }
    ret(cpu, 0);
}

void GetRenderState(App*, CPU& cpu)
{
    const reg32 id = arg(cpu, 2);
    reg32* value = guest<reg32>(arg(cpu, 3));
    reg32* extra = guest<reg32>(arg(cpu, 4));
    switch (id)
    {
    case 1:
    {
        const float f = (s_states.factor & 0xff) / 255.0f;
        memcpy(value, &f, 4);
        return ret(cpu, 1);
    }
    case 2:
        for (int i = 1; i < 7; ++i)
            if (s_compare[i] == s_states.depthFunc)
                *value = i;
        return ret(cpu, 1);
    case 3:
        *value = s_states.fog;
        return ret(cpu, 1);
    case 4:
        *value = s_states.cull;
        return ret(cpu, 1);
    case 6:
    case 7:
        if (*value > 1 || !extra)
            return ret(cpu, 0);
        for (int i = 1; i < 5; ++i)
            if (s_address[i] == s_states.address[id - 6][*value])
                *extra = i;
        return ret(cpu, 1);
    case 9:
        *value = s_states.linear;
        return ret(cpu, 1);
    }
    ret(cpu, 0);
}

void SendCommand(App*, CPU& cpu)
{
    const reg32 id = arg(cpu, 2);
    LOG_ONCE("did3d: SendCommand %u", unsigned(id));
    ret(cpu, id == 1 || id == 6);
}

// ---- Images and pictures -------------------------------------------------------------------------------------------

// The colour most of a column of an image has: the median of each channel, so a figure that touches the end does not count.
uint32_t columnColour(const uint32_t* pixels, uint32_t stride, uint32_t height)
{
    static std::vector<uint8_t> s_channel;
    uint32_t colour = 0xff000000;
    for (int shift = 0; shift < 24; shift += 8)
    {
        s_channel.resize(height);
        for (uint32_t y = 0; y < height; ++y)
            s_channel[y] = uint8_t(pixels[y * stride] >> shift);
        std::nth_element(s_channel.begin(), s_channel.begin() + height / 2, s_channel.end());
        colour |= uint32_t(s_channel[height / 2]) << shift;
    }
    return colour;
}

// Description: 0 flags (1 colour key), 1 width, 2 height, 3 format, 8 pixels, 9 colour key.
void ImageLoad(App*, CPU& cpu)
{
    settleEnd();
    reg32* out = guest<reg32>(arg(cpu, 2));
    const reg32* d = guest<reg32>(arg(cpu, 3));
    *out = 0;
    const uint32_t width = d[1], height = d[2];
    if (!width || !height || width > 1024 || height > 1024 || !d[8])
        return ret(cpu, 0);
    PixelFormat format;
    memcpy(&format, d + 3, sizeof(format));
    Image* image = new Image();
    image->width = width;
    image->height = height;
    image->keyed = (d[0] & 1) != 0;
    image->references = 1;
    render::TextureDesc desc = { pf::texture::FormatARGB8888, 1, false, false, uint16_t(nextPower(width)), uint16_t(nextPower(height)) };
    image->storage = gpu().createTexture(desc);
    if (!image->storage)
    {
        delete image;
        return ret(cpu, 0);
    }
    std::vector<uint32_t> pixels(size_t(desc.width) * desc.height, 0);
    convert(format, guest<uint8_t>(d[8]), width * pixelBytes(format.bits), width, height, pixels.data(), desc.width, image->keyed, d[9]);
    gpu().writeTexture(image->storage, 0, 0, pixels.data(), desc.width * 4);
    for (int side = 0; side < 2; ++side)
        image->sides[side] = columnColour(pixels.data() + (side ? width - 1 : 0), desc.width, height);
    image->handle = newHandle(MagicImage, 0x24, image);
    *out = image->handle;
    ret(cpu, 1);
}

void releaseImage(Image* image)
{
    if (!image || --image->references)
        return;
    gpu().release(image->storage);
    freeHandle(image->handle);
    delete image;
}

void ImageUnload(App*, CPU& cpu)
{
    settleEnd();
    reg32* handle = guest<reg32>(arg(cpu, 2));
    releaseImage(object<Image>(*handle, MagicImage));
    *handle = 0;
    ret(cpu, 1);
}

void PictureAdd(App*, CPU& cpu)
{
    settleEnd();
    Image* image = object<Image>(arg(cpu, 2), MagicImage);
    reg32* out = guest<reg32>(arg(cpu, 4));
    *out = 0;
    if (!image)
        return ret(cpu, 0);
    Picture* p = new Picture();
    p->image = image;
    ++image->references;
    p->left = p->top = -2;
    p->right = p->bottom = -1;
    p->mode = arg(cpu, 3);
    p->handle = newHandle(MagicPicture, 0x24, p);
    s_pictures.push_back(p);
    *out = p->handle;
    ret(cpu, 1);
}

void PictureRemove(App*, CPU& cpu)
{
    settleEnd();
    reg32* handle = guest<reg32>(arg(cpu, 2));
    Picture* p = object<Picture>(*handle, MagicPicture);
    *handle = 0;
    if (p)
    {
        s_pictures.erase(std::remove(s_pictures.begin(), s_pictures.end(), p), s_pictures.end());
        releaseImage(p->image);
        freeHandle(p->handle);
        delete p;
        s_changed = true;
    }
    ret(cpu, 1);
}

// Rectangle: 1 left, 2 right, 3 top, 4 bottom.
void PictureSetRect(App* app, CPU& cpu)
{
    settleEnd();
    Picture* p = object<Picture>(arg(cpu, 2), MagicPicture);
    const reg32* r = guest<reg32>(arg(cpu, 3));
    if (!p)
        return ret(cpu, 0);
    p->left = int(r[1]);
    p->right = int(r[2]);
    p->top = int(r[3]);
    p->bottom = int(r[4]);
    showPictures(app, cpu);
    ret(cpu, 1);
}

void PictureMoveTo(App* app, CPU& cpu)
{
    settleEnd();
    Picture* p = object<Picture>(arg(cpu, 2), MagicPicture);
    if (!p)
        return ret(cpu, 0);
    const int x = int(arg(cpu, 3)), y = int(arg(cpu, 4));
    p->right += x - p->left;
    p->left = x;
    p->bottom += y - p->top;
    p->top = y;
    showPictures(app, cpu);
    ret(cpu, 1);
}

}

void install(win32::WinApplication* app)
{
    win32::Library* library = new win32::Library("did3d.dll");
#define ADD(name) library->registerSymbol(#name, &name)
    ADD(GetDriverName); ADD(EnumerateDevices); ADD(StartDriver); ADD(StartDevice); ADD(StopDevice); ADD(StopDriver);
    ADD(SetBackdrop); ADD(BeginScene); ADD(EndScene); ADD(GetTextureFormats); ADD(LoadTexture); ADD(QueryTexture);
    ADD(ConvertTexture); ADD(UnloadTexture); ADD(LockTexture); ADD(UnlockTexture); ADD(ReloadTexture);
    ADD(DrawPrimitiveBegin); ADD(DrawPrimitiveContinue); ADD(DrawPrimitiveEnd); ADD(GetState); ADD(SetState);
    ADD(GetDriverCaps); ADD(GetRenderState); ADD(SetRenderState); ADD(SendCommand); ADD(ImageLoad); ADD(ImageUnload);
    ADD(PictureAdd); ADD(PictureRemove); ADD(PictureSetRect); ADD(PictureMoveTo);
#undef ADD
    library->registerSymbols(app);
}

void shutdown() {}

void hide(bool hidden) { s_hidden = hidden; }

void showChanges(win32::WinApplication* app, x86::CPU& cpu)
{
    if (s_changed)
        showPictures(app, cpu);
}

Shown shown()
{
    const Shown result = { s_shown, s_waitedUs / 1000 };
    s_shown = s_waitedUs = 0;
    return result;
}

void dumpFrame() { s_dumpNext = true; }

uint32_t picturesSoFar()                                { return *static_cast<volatile uint32_t*>(&s_frames); }

int helperThread()                                      { return s_helperThread; }

void logShared()
{
    pf::logInfo("watchdog: draws noted %u, taken %u; scenes ended by the game %u, handed over %u; working %u, helper asleep %u",
                unsigned(s_noted.load()), unsigned(s_taken.load()), unsigned(s_asked.load()), unsigned(s_ended.load()),
                unsigned(s_working.load()), unsigned(s_helperSleeps.load()));
}

void toGame(float& x, float& y)
{
    const Canvas c = canvas(Whole);
    x = std::min(std::max((x * Wide - c.left) / (s_width * c.scaleX), 0.0f), 1.0f);
    y = std::min(std::max((y * High - c.top) / (s_height * c.scaleY), 0.0f), 1.0f);
}

uint32_t sceneNumber() { return s_sceneOpen ? s_scenes : ++s_scenes; }

bool drawing() { return s_sceneOpen && !s_drawOpen; }

bool beginList(const uint32_t* description, Vertex*& vertices, uint16_t*& indices)
{
    if (!openDraw(description, description[10]))
        return false;
    vertices = guest<Vertex>(vertexRoom());
    indices = guest<uint16_t>(s_draw.sourceIndices);
    return true;
}

void endList(uint32_t vertices, uint32_t indices) { closeDraw(vertices, indices); }

bool beginMesh(const uint32_t* description) { return openDraw(description, 0); }

void endMesh(const sc76::native::Mesh& mesh)
{
    s_drawOpen = false;
    s_draw.mesh = &mesh;
    if (!s_frame || s_hidden)                       // nothing to see, but its own colours are kept
    {
        settleAll();
        sc76::native::draw(mesh);
        sc76::native::drawn();
        return;
    }
    addDraw();
    tellHelper(2 * mesh.vertexCount + 100);
}

void setSides(uint32_t sides) { s_states.cull = sides; }

void setAddress(uint32_t stage, uint32_t mode)
{
    if (stage < 2 && mode >= 1 && mode <= 4)
        s_states.address[0][stage] = s_states.address[1][stage] = s_address[mode];
}

void settle() { settleAll(); }

void helpUntil(bool (*done)())
{
    publish();
    waitFor(done);
}

}
