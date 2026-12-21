#pragma once
#include "did3d.h"
#include "guestcode.h"

namespace sc76
{

namespace native
{

typedef did3d::Vertex Vertex;

inline uint32_t bits(float f)           { uint32_t u; memcpy(&u, &f, 4); return u; }

struct View
{
    reg32       unknown;
    float       left, top, right, bottom;
    float       scaleX, scaleY, near, far, depthScale, depth;
    reg32       fog;
    float       fogStart, fogEnd, fogScale;
    reg32       fogTable[1024];
    reg32       fogCallback;
};
static_assert(offsetof(View, fogTable) == 0x3c && offsetof(View, fogCallback) == 0x103c, "View");
const reg32 ViewAddress = 0x4e4308;

struct Clip
{
    float       x, y, z;
    uint32_t    diffuse, specular;
    float       rhw, uv[2][2];
    float       X, Y, Z;
    uint32_t    code;
};
static_assert(sizeof(Clip) == 0x38 && sizeof(Vertex) == 40, "Clip");

struct Mist
{
    const uint8_t*  cells;
    float           strength;
};

enum Culling : uint8_t { None, Screen, Plane };

struct Lamp
{
    enum : reg32 { Round = 1, Side = 2, Cone = 4 };
    reg32       kind;
    float       place[3], axis[3];
    float       strength;
    uint32_t    colour;
    float       radius, outer, inner;
    reg32       zones, zoneCount;
};

struct Mesh
{
    uint32_t        vertexCount, triangleCount;
    const float*    positions;
    const float*    uv[2];
    const uint16_t* corners;
    const float*    planes;
    float           toView[12];
    uint8_t         layers;
    bool            clipped;
    bool            fog, farEnd;
    Culling         culling;
    bool            scrolls;
    float           scroll[2][2];
    Mist            mist;

    const uint8_t*  normals;
    uint32_t*       own;
    const uint8_t*  alphas;
    bool            fresh;
    bool            placed;
    bool            mainLamp;
    uint32_t        alpha, ambient, colour;
    uint32_t        scene;
    float           world[12];
    float           sphere[5];
    reg32           main;
    const Lamp*     lamps;
    uint32_t        lampCount;
    uint32_t        check;
    const char*     name;
};

template<class T> struct Room
{
    T*          data = nullptr;
    uint32_t    size = 0;
    T* of(uint32_t n)
    {
        if (n > size)
        {
            size = n + n / 2 + 1024;
            data = static_cast<T*>(realloc(data, size * sizeof(T)));
        }
        return data;
    }
};

struct Circles
{
    enum { Most = 256 };
    reg32       entries = 0, count = 0;
    uint32_t    scene = 0;
    float       x[Most + 16], z[Most + 16], r[Most + 16];
};

struct Bench
{
    Room<Clip>      clip;
    Room<uint32_t>  sum, zones;
    Room<float>     depths;
    Circles         circles;
    uint16_t        places[0x10000];
};

enum { MostLamps = 65 };
bool gatherLamps(Mesh& mesh, Lamp* lamps, reg32 material);
void light(const Mesh& mesh, uint8_t* out, uint32_t stride, Bench& bench);
bool knowsZones(reg32 list, reg32 count);
const uint32_t* zoneLight(const Mesh& mesh, const Lamp& lamp, Bench& bench);
void splitColours(uint32_t count, const uint32_t* in, uint8_t* out, uint32_t stride, const uint32_t* alpha);
void transform(const float* toView, bool fog, const Mist& mist, const float* in, uint32_t count, Vertex* out, Bench& bench);
void transform(const float* toView, bool fog, bool farEnd, const Mist& mist, const float* in, uint32_t count, Clip* out, uint8_t* specular, uint32_t stride);
void copyTexture(const float* in, uint32_t count, uint8_t* out, uint32_t stride);
struct Triangles
{
    const Clip*     vertices;
    uint32_t        vertexCount, count;
    const uint16_t* corners;
    Culling         culling;
    const float     *positions, *planes;
    bool            fog;
    Mist            mist;
};
struct Made { uint32_t vertices, indices; bool cut; };
Made makeTriangles(const Triangles& triangles, uint16_t (&places)[0x10000], Vertex* vertices, uint16_t* indices);
Mist mist(const View& view);
void giveMist();
struct Drawn { const Vertex* vertices; const uint16_t* indices; uint32_t vertexCount, indexCount; };
Drawn draw(const Mesh& mesh);
void drawn();

}

}
