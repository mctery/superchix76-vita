#pragma once
#include <cstdint>

namespace win32 { class WinApplication; }
namespace x86 { struct CPU; }

namespace did3d
{

void install(win32::WinApplication* app);
void shutdown();
void dumpFrame();

// The game looks for messages: shows what it has changed about its still pictures and not shown yet.
void showChanges(win32::WinApplication* app, x86::CPU& cpu);

// While the game is hidden it draws as always, which prepares what it needs to draw again, but there are no pictures of it.
void hide(bool hidden);

// Pictures shown since the last call, and the time in ms the game has waited for the GPU and the display doing it.
struct Shown { uint32_t pictures, waited; };
Shown shown();

// What the game writes through the pointers DrawPrimitiveBegin returns (D3DFVF_TLVERTEX with two texture coordinates).
struct Vertex
{
    float       x, y, z, rhw;
    uint32_t    diffuse, specular;
    float       uv[2][2];
};

enum : uint32_t
{
    MaxVertices     = 35000,        // of one scene in the original; here of one draw
    MaxIndices      = 105000
};

uint32_t sceneNumber();                 // counts the scenes begun; a new number at each call while there is none

// For the native drawing functions (fastdraw.cpp): a list of triangles with shared vertices, in the place of
// DrawPrimitiveBegin (same description), DrawPrimitiveContinue and DrawPrimitiveEnd.
bool beginTriangles(const uint32_t* description, Vertex*& vertices, uint16_t*& indices);
void endTriangles(uint32_t vertices, uint32_t indices);

}
