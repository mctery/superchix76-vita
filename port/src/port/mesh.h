#pragma once
// The meshes of the track, the cars and everything else in the world on their way to the display. The game lights, transforms and
// clips the vertices of each mesh before it goes on to the next one. Here the game's thread only notes what that takes (Mesh), and
// the helper of the renderer (did3d.cpp) does it while the game goes on:
//   fastmesh.cpp    the game's side, and the order of the work
//   fastlamps.cpp   the lights that reach a mesh and what they add
//   fastlight.cpp   the light zones of the track, light from one side, colours
//   fastdraw.cpp    transforming, clipping, the mist on the track
// The order of every calculation is the original's, so the results are the same bit for bit; ../scripts/compare.py on two records
// of a race (record.cpp) shows whether that is still so.
#include "did3d.h"
#include "guestcode.h"

namespace sc76
{

namespace native
{

typedef did3d::Vertex Vertex;

inline uint32_t bits(float f)           { uint32_t u; memcpy(&u, &f, 4); return u; }

struct View                             // 0x4e4308: the camera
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

// Patches of mist on the track (0x4081f0): the screen is divided into cells that know from which depth to which the mist reaches.
struct Mist
{
    const uint8_t*  cells;              // none: no mist
    float           strength;
};

enum Culling : uint8_t { None, Screen, Plane };     // triangles that show their back: kept, found on the screen or by their normal

struct Lamp                             // a light as it was when the mesh was drawn
{
    enum : reg32 { Round = 1, Side = 2, Cone = 4 };
    reg32       kind;
    float       place[3], axis[3];
    float       strength;
    uint32_t    colour;
    float       radius, outer, inner;   // how far it reaches; half the angles of a cone
    reg32       zones, zoneCount;       // of the track that make it darker or brighter
};

struct Mesh
{
    uint32_t        vertexCount, triangleCount;
    const float*    positions;          // three for each vertex
    const float*    uv[2];
    const uint16_t* corners;            // three for each triangle
    const float*    planes;             // the normal of each triangle
    float           toView[12];         // matrix: three axes and the origin
    uint8_t         layers;             // of textures
    bool            clipped;            // it may have to be, else all of it is visible
    bool            fog, farEnd;        // farEnd: the far end of the view cuts it off
    Culling         culling;
    bool            scrolls;            // the textures move
    float           scroll[2][2];
    Mist            mist;

    const uint8_t*  normals;            // of the vertices, as bytes, 16 from one to the next
    uint32_t*       own;                // its colours by the lights that stand still, kept from picture to picture
    const uint8_t*  alphas;             // one for each vertex, or none
    bool            fresh;              // light its own colours anew
    bool            placed;             // it has a matrix of its own (world)
    bool            mainLamp;           // the first lamp is the main light
    uint32_t        alpha, ambient, colour;
    uint32_t        scene;
    float           world[12];
    float           sphere[5];          // around it: -, x, y, z, radius
    reg32           main;               // the main light, which is in the list of lamps, too
    const Lamp*     lamps;              // the ones that move and reach it
    uint32_t        lampCount;
    uint32_t        check;              // of what it points at, for tests
    const char*     name;               // of its material, too
};

template<class T> struct Room           // memory that grows, for values that are written at once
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

struct Circles                          // around the light zones of a set, read once for each picture
{
    enum { Most = 256 };
    reg32       entries = 0, count = 0;
    uint32_t    scene = 0;
    float       x[Most + 16], z[Most + 16], r[Most + 16];
};

struct Bench                            // what a thread needs to work on a mesh: the helper has one, and the game's thread
{
    Room<Clip>      clip;
    Room<uint32_t>  sum, zones;
    Room<float>     depths;
    Circles         circles;
    uint16_t        places[0x10000];
};

// fastlamps.cpp
enum { MostLamps = 65 };                // of a mesh: the ones that move, and the main light
bool gatherLamps(Mesh& mesh, Lamp* lamps, reg32 material);      // false: one of them is of a kind that only the game itself can do
void light(const Mesh& mesh, uint8_t* out, uint32_t stride, Bench& bench);     // puts in the colours of the vertices, diffuse and specular
// fastlight.cpp
bool knowsZones(reg32 list, reg32 count);
const uint32_t* zoneLight(const Mesh& mesh, const Lamp& lamp, Bench& bench);    // none: no zone reaches the mesh
void splitColours(uint32_t count, const uint32_t* in, uint8_t* out, uint32_t stride, const uint32_t* alpha);
// fastdraw.cpp
void transform(const float* toView, bool fog, const Mist& mist, const float* in, uint32_t count, Vertex* out, Bench& bench);
void transform(const float* toView, bool fog, bool farEnd, const Mist& mist, const float* in, uint32_t count, Clip* out, uint8_t* specular, uint32_t stride);
void copyTexture(const float* in, uint32_t count, uint8_t* out, uint32_t stride);
struct Triangles
{
    const Clip*     vertices;
    uint32_t        vertexCount, count;
    const uint16_t* corners;
    Culling         culling;
    const float     *positions, *planes;    // for Culling Plane
    bool            fog;
    Mist            mist;
};
struct Made { uint32_t vertices, indices; bool cut; };  // cut: a triangle had to be clipped
Made makeTriangles(const Triangles& triangles, uint16_t (&places)[0x10000], Vertex* vertices, uint16_t* indices);   // MaxVertices, MaxIndices
Mist mist(const View& view);            // for the next draw of the game
void giveMist();                        // to the game's own functions
// fastmesh.cpp
struct Drawn { const Vertex* vertices; const uint16_t* indices; uint32_t vertexCount, indexCount; };
Drawn draw(const Mesh& mesh);           // by the helper; stays as it is until the next one
void drawn();                           // the helper is done with the mesh

}

}
