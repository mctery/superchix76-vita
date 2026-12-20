// The draws of the game (see mesh.h). The parts of a mesh that stays in memory (0x4585e0, 0x458820) go to the helper as a Mesh. Lists of
// triangles the game makes for each picture (0x4589d0, 0x458b40: smoke, tracks of the tyres, reflections) are drawn at once, as the
// game writes the next ones into the same memory.
#include "mesh.h"

#include <platform/config.h>
#include <platform/log.h>

#include <algorithm>
#include <atomic>
#include <initializer_list>
#include <string>
#include <vector>

namespace sc76
{

void sub_457c20_guest(App* app, CPU& cpu);
void sub_437030_guest(App* app, CPU& cpu);
void sub_4585e0_guest(App* app, CPU& cpu);
void sub_458820_guest(App* app, CPU& cpu);
void sub_465870(App* app, CPU& cpu);

namespace native
{

namespace
{

// ---- The way to the helper ------------------------------------------------------------------------------------------

// Meshes lie in a ring: s_noted have been written, s_drawn of them are done. Their lamps lie behind one another, until none is needed.
enum { Meshes = 128, LampRoom = 2048 };
Mesh                    s_meshes[Meshes];
Lamp                    s_lampRoom[LampRoom];
uint32_t                s_noted, s_lampsUsed;
std::atomic<uint32_t>   s_drawn{0};

Mesh& nextMesh()
{
    const auto room = [] { return s_noted - s_drawn.load(std::memory_order_acquire) < Meshes; };
    if (!room())
        did3d::helpUntil(room);
    if (s_drawn.load(std::memory_order_acquire) == s_noted)
        s_lampsUsed = 0;
    else if (s_lampsUsed + MostLamps > LampRoom)
        did3d::settle(), s_lampsUsed = 0;
    return s_meshes[s_noted % Meshes];
}

Bench s_helper, s_game;                         // for the helper's work (done by one thread at a time) and for the lists

// ---- Descriptions ---------------------------------------------------------------------------------------------------

const reg32 State = 0x4e53d4, Callback = 0x4e40c8;

inline const View& view()               { return *at<View>(ViewAddress); }
inline bool farEnd()                    { const reg32 s = word(State); return word(s + 0x154) != 2 || word(s + 0x16c) != 1; }

// For DrawPrimitiveBegin: 0x4594f0, the textures of a material and which sides of its triangles are drawn.
struct Description
{
    reg32 d[11] = {};
    Description(App* app, CPU& cpu, reg32 material, reg32 alpha, reg32 layer, reg32 layerFunction)
    {
        const reg32* m = at<reg32>(material);
        d[1] = 0x10001;                             // a list with indices
        d[2] = layerFunction ? callAddress(app, cpu, layerFunction, { Callback }) : layer;
        d[3] = alpha;
        did3d::setSides(m[6] == 1 ? (word(0x4e415c) != 0) + 2 : 1);
        const reg32 state = word(State);
        d[4] = word(state + 0x13c) == 1 ? std::min<reg32>(m[7], 2) : 0;
        for (reg32 i = 0; i < d[4]; ++i)
        {
            const reg32 texture = m[9 + i];
            d[7 + i] = word(texture + 0x38);
            const reg32* ready = at<reg32>(texture + 0x1f8);            // the first place where 0x465870 looks
            d[5 + i] = ready[0] == state && !ready[2] ? ready[1] : call(app, cpu, sub_465870, { state, texture });
            const reg32 address = word(0x4e5390 + 4 * m[17 + i]);
            if (word(0x4e534c + 4 * i) != address)
            {
                *at<reg32>(0x4e534c + 4 * i) = address;
                did3d::setAddress(i, address);
            }
        }
    }
};

// ---- Parts of a mesh ------------------------------------------------------------------------------------------------

// What a material does with the vertices (0x45d860): a list of functions with their data. Two of them do something.
struct Effects
{
    reg32 lamps = 0, scroll = 0;
    bool known = true;
    explicit Effects(reg32 material)
    {
        const reg32 *m = at<reg32>(material), *function = at<reg32>(0x4f0c9c), *data = at<reg32>(m[27]);
        for (reg32 mask = m[25], left = m[26]; left && mask; mask >>= 1, function += 4)
        {
            if (!(mask & 1))
                continue;
            const reg32 d = *data++;
            --left;
            if (*function == 0x460430)
                lamps = d;
            else if (*function == 0x497440)
                scroll = d;
            else if (*function != 0x422e70 && *function != 0x462460)
                known = false;
        }
    }
};

// late=1 (tests): the helper waits as long as it can, and it is an error when what a mesh points at has changed meanwhile.
const bool& late()                      { static const bool s_late = pf::Config::getBool("late", false); return s_late; }

uint32_t check(const Mesh& m)
{
    uint32_t h = 2166136261u;
    const auto add = [&](const void* data, uint32_t words) {
        for (const uint32_t* p = static_cast<const uint32_t*>(data); p && words; --words)
            h = (h ^ *p++) * 16777619u;
    };
    add(m.positions, 3 * m.vertexCount);
    add(m.normals - 0xc, 4 * m.vertexCount);
    for (int i = 0; i < m.layers; ++i)
        add(m.uv[i], 2 * m.vertexCount);
    add(m.alphas, m.vertexCount / 4);
    add(m.corners, 3 * m.triangleCount / 2);
    if (m.culling == Plane)
        add(m.planes, 3 * m.triangleCount);
    return h;
}

// The processor of the Vita wants numbers at multiples of four. The emulator does not mind others.
void checkPlaces(std::initializer_list<const void*> places)
{
    for (const void* place : places)
        if (reinterpret_cast<uintptr_t>(place) & 3)
            LOG_ONCE("mesh: data at an odd address, %p", place);
}

void test(Mesh& m, reg32 name)
{
    checkPlaces({ m.positions, m.normals, m.own, m.alphas, m.uv[0], m.uv[1], m.planes });
    static std::vector<Mesh> s_scene;                       // the meshes of the last one: which of them the game changes
    static std::vector<std::string> s_changing;
    static uint32_t s_number = 0;
    m.check = check(m);
    m.name = at<char>(name);
    if (s_number != m.scene)
        for (const Mesh& old : s_scene)
            if (check(old) != old.check && std::find(s_changing.begin(), s_changing.end(), old.name) == s_changing.end())
            {
                s_changing.push_back(old.name);
                pf::logInfo("mesh: after scene %u the game changes the part of %u vertices, material %s", unsigned(old.scene), unsigned(old.vertexCount), old.name);
            }
    if (s_number != m.scene)
        s_scene.clear(), s_number = m.scene;
    s_scene.push_back(m);
}

// Notes a part of a mesh (part, matrix to the view). False: only the game itself can draw it.
bool notePart(App* app, CPU& cpu, bool clipped)
{
    const reg32 part = arg(cpu, 1);
    const reg32* p = at<reg32>(part);
    const reg32 material = p[10];
    const Effects effects(material);
    const uint32_t count = p[11];
    if (!did3d::drawing() || !effects.known || !effects.lamps || word(word(State) + 0x14c) == 2 || !count || count > 0xffff)
        return false;
    Mesh& m = nextMesh();
    const reg32 world = word(clipped ? 0x4e4204 : 0x4e41a4);
    m.vertexCount = count;
    m.positions = at<float>(p[12]);
    m.own = at<uint32_t>(p[13]);
    m.alphas = p[14] ? at<uint8_t>(p[14]) : nullptr;
    m.normals = at<uint8_t>(p[15] + 0xc);
    m.fresh = p[3] == 4 || (p[3] == 2 && !p[4]) || (p[3] == 3 && !((p[5] - 1) & p[4]));
    m.alpha = uint32_t(int32_t(*at<float>(material + 0x10) * 255.0f));
    m.placed = world != 0;
    if (world)
        memcpy(m.world, at<float>(world), sizeof(m.world));
    memcpy(m.sphere, at<float>(0x4e42d8), sizeof(m.sphere));
    if (!gatherLamps(m, s_lampRoom + s_lampsUsed, effects.lamps))
        return false;

    const Description description(app, cpu, material, (p[9] + word(material + 0x14)) >> 1, p[6], p[7]);
    if (!did3d::beginMesh(description.d))
        return true;
    ++*at<reg32>(part + 0x10);                      // how often it has been lit
    s_lampsUsed += m.lampCount;
    m.triangleCount = p[19];
    m.corners = at<uint16_t>(p[20]);
    m.planes = at<float>(p[21]);
    memcpy(m.toView, at<float>(arg(cpu, 2)), sizeof(m.toView));
    m.layers = uint8_t(description.d[4]);
    for (int i = 0; i < m.layers; ++i)
        m.uv[i] = at<float>(p[17 + i]);
    m.clipped = clipped;
    m.fog = view().fog != 0;
    m.farEnd = farEnd();
    m.culling = word(material + 0x18) == 2 ? None : (p[1] & 4) && !arg(cpu, 3) ? Plane : Screen;
    m.mist = mist(view());
    m.scrolls = false;
    if (effects.scroll)                             // 0x497440
        for (int i = 0; i < 2; ++i)
        {
            const reg32* s = at<reg32>(effects.scroll + 20 * i);
            m.scrolls |= s[0] != 0;
            m.scroll[i][0] = m.scroll[i][1] = 0.0f;
            if (s[0])
                memcpy(m.scroll[i], s + 3, 8);
        }
    if (clipped)
        cpu.fpu.control.word |= 0xc00;              // the game's clipping leaves the x87 rounding towards zero
    if (late())
        test(m, word(material + 0xc));
    ++s_noted;
    did3d::endMesh(m);
    return true;
}

void drawPart(App* app, CPU& cpu, bool clipped, void (*game)(App*, CPU&))
{
    if (notePart(app, cpu, clipped))
        return ret(cpu);
    LOG_ONCE("mesh: the game draws a part itself (material %08x)", unsigned(word(arg(cpu, 1) + 0x28)));
    did3d::settle();                                // both use the same colours
    giveMist();
    game(app, cpu);
}

}

// All of the part is visible.
void sub_4585e0(App* app, CPU& cpu)     { drawPart(app, cpu, false, sub_4585e0_guest); }
// It may have to be clipped (... and whether it has a matrix of its own).
void sub_458820(App* app, CPU& cpu)     { drawPart(app, cpu, true, sub_458820_guest); }

// The helper: from a Mesh to what the game would have written for it.
Drawn draw(const Mesh& m)
{
    static Room<Vertex> s_vertices;
    static Room<uint16_t> s_indices;
    const uint32_t count = m.vertexCount;
    if (late() && m.check != check(m))
        pf::logError("mesh: a part of %u vertices, material %s, has changed before it was drawn", unsigned(count), m.name);
    Drawn result = { nullptr, m.corners, count, 3 * m.triangleCount };
    if (!m.clipped)
    {
        Vertex* const v = s_vertices.of(count);
        transform(m.toView, m.fog, m.mist, m.positions, count, v, s_helper);
        for (int i = 0; i < m.layers; ++i)
            copyTexture(m.uv[i], count, reinterpret_cast<uint8_t*>(v->uv[i]), sizeof(Vertex));
        light(m, reinterpret_cast<uint8_t*>(&v->diffuse), sizeof(Vertex), s_helper);
        if (m.scrolls)
            for (uint32_t k = 0; k < count; ++k)
                for (int i = 0; i < m.layers; ++i)
                    v[k].uv[i][0] += m.scroll[i][0], v[k].uv[i][1] += m.scroll[i][1];
        result.vertices = v;
        return result;
    }
    Clip* const c = s_helper.clip.of(count);
    transform(m.toView, m.fog, m.farEnd, m.mist, m.positions, count, c, reinterpret_cast<uint8_t*>(&c->specular), sizeof(Clip));
    for (int i = 0; i < m.layers; ++i)
        copyTexture(m.uv[i], count, reinterpret_cast<uint8_t*>(c->uv[i]), sizeof(Clip));
    light(m, reinterpret_cast<uint8_t*>(&c->diffuse), sizeof(Clip), s_helper);
    if (m.scrolls)
        for (uint32_t k = 0; k < count; ++k)
            for (int i = 0; i < m.layers; ++i)
                c[k].uv[i][0] += m.scroll[i][0], c[k].uv[i][1] += m.scroll[i][1];
    Vertex* const v = s_vertices.of(did3d::MaxVertices);
    uint16_t* const indices = s_indices.of(did3d::MaxIndices);
    const Made made = makeTriangles(Triangles{ c, count, m.triangleCount, m.corners, m.culling, m.positions, m.planes, m.fog, m.mist }, s_helper.places, v, indices);
    return Drawn{ v, indices, made.vertices, made.indices };
}

void drawn()                            { s_drawn.fetch_add(1, std::memory_order_release); }

// The windows of the cars (parts, car): the surroundings move along them, so the places in the texture change for each picture. The helper
// has to be done with them.
void sub_437030(App* app, CPU& cpu)
{
    static uint32_t s_last;
    const reg32* parts = at<reg32>(arg(cpu, 1));
    for (int i = 0; i < int(parts[0]); ++i)
    {
        const float* positions = at<float>(word(parts[1 + i * 0x7c] + 0x30));
        for (uint32_t k = s_noted; k != s_drawn.load(std::memory_order_acquire); --k)
            if (s_meshes[(k - 1) % Meshes].positions == positions)
            {
                s_last = k;
                did3d::helpUntil([] { return int32_t(s_drawn.load(std::memory_order_acquire) - s_last) >= 0; });
                break;
            }
    }
    sub_437030_guest(app, cpu);
}

// A new camera: the helper uses it, too.
void sub_457c20(App* app, CPU& cpu)
{
    did3d::settle();
    sub_457c20_guest(app, cpu);
}

// ---- Lists of triangles ---------------------------------------------------------------------------------------------

namespace
{

struct List                             // the game's description of one
{
    reg32       unknown, flags, material;
    reg32       volume[11];
    reg32       layer, layerFunction;
    reg32       vertexCount, positions, diffuse, specular, unknown2, uv[2];
    reg32       triangleCount, corners;
    reg32 alpha() const                 { return flags & 1 ? 0 : word(material + 0x14); }
};
static_assert(offsetof(List, layer) == 0x38 && offsetof(List, vertexCount) == 0x40 && offsetof(List, triangleCount) == 0x5c, "List");

}

// All of it is visible (list, matrix to the view). Its colours come with the fog.
void sub_4589d0(App* app, CPU& cpu)
{
    const List& l = *at<List>(arg(cpu, 1));
    const uint32_t count = l.vertexCount, corners = 3 * l.triangleCount;
    if (late())
        checkPlaces({ &l, at<float>(l.positions), at<float>(l.diffuse), at<float>(l.specular), at<float>(l.uv[0]), at<float>(l.uv[1]) });
    Description description(app, cpu, l.material, l.alpha(), l.layer, l.layerFunction);
    description.d[9] = count;
    description.d[10] = corners;
    Vertex* v;
    uint16_t* indices;
    if (!did3d::beginList(description.d, v, indices))
        return ret(cpu);
    transform(at<float>(arg(cpu, 2)), false, Mist{ nullptr, 0.0f }, at<float>(l.positions), count, v, s_game);
    for (reg32 i = 0; i < description.d[4]; ++i)
        copyTexture(at<float>(l.uv[i]), count, reinterpret_cast<uint8_t*>(v->uv[i]), sizeof(Vertex));
    const uint32_t *diffuse = at<uint32_t>(l.diffuse), *specular = at<uint32_t>(l.specular);
    for (uint32_t i = 0; i < count; ++i)
        v[i].diffuse = diffuse[i], v[i].specular = specular[i];
    memcpy(indices, at<uint16_t>(l.corners), corners * 2);
    did3d::endList(count, corners);
    ret(cpu);
}

// It may have to be clipped. The fog goes into the game's own specular colours first.
void sub_458b40(App* app, CPU& cpu)
{
    const List& l = *at<List>(arg(cpu, 1));
    const uint32_t count = l.vertexCount;
    if (late())
        checkPlaces({ &l, at<float>(l.positions), at<float>(l.diffuse), at<float>(l.specular), at<float>(l.uv[0]), at<float>(l.uv[1]) });
    const Mist m = mist(view());
    const bool fog = view().fog != 0;
    Clip* const c = s_game.clip.of(count);
    transform(at<float>(arg(cpu, 2)), fog, farEnd(), m, at<float>(l.positions), count, c, at<uint8_t>(l.specular), 4);
    const reg32 layers = std::min<reg32>(word(l.material + 0x1c), 2);
    for (reg32 i = 0; i < layers; ++i)
        copyTexture(at<float>(l.uv[i]), count, reinterpret_cast<uint8_t*>(c->uv[i]), sizeof(Clip));
    const uint32_t *diffuse = at<uint32_t>(l.diffuse), *specular = at<uint32_t>(l.specular);
    for (uint32_t i = 0; i < count; ++i)
        c[i].diffuse = diffuse[i], c[i].specular = specular[i];
    Description description(app, cpu, l.material, l.alpha(), l.layer, l.layerFunction);
    description.d[9] = did3d::MaxVertices;
    description.d[10] = did3d::MaxIndices;
    Vertex* v;
    uint16_t* indices;
    if (!did3d::beginList(description.d, v, indices))
        return ret(cpu);
    const Made made = makeTriangles(Triangles{ c, count, l.triangleCount, at<uint16_t>(l.corners), word(l.material + 0x18) == 2 ? None : Screen, nullptr, nullptr,
                                               fog, m }, s_game.places, v, indices);
    if (made.cut)
        cpu.fpu.control.word |= 0xc00;              // see notePart
    did3d::endList(made.vertices, made.indices);
    ret(cpu);
}

}

}
