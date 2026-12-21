#pragma once
#include <cstdint>

namespace sc76 { namespace native { struct Mesh; } }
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

// For the watchdog (watchdog.cpp): pictures counted since the start, the helper's thread, and a log line about the work the game's
// thread shares with it.
uint32_t picturesSoFar();
int helperThread();
void logShared();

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

// From a place on the display to the one in the game's picture that is shown there, both from 0 to 1.
void toGame(float& x, float& y);

uint32_t sceneNumber();                 // counts the scenes begun; a new number at each call while there is none

// For the native drawing functions (fastmesh.cpp), in the place of DrawPrimitiveBegin (same description) and DrawPrimitiveEnd: a list
// of triangles with room for the numbers of vertices and indices in the description, and a mesh, whose vertices the helper makes.
bool drawing();                         // a scene is open
bool beginList(const uint32_t* description, Vertex*& vertices, uint16_t*& indices);
void endList(uint32_t vertices, uint32_t indices);
bool beginMesh(const uint32_t* description);
void endMesh(const sc76::native::Mesh& mesh);
void setSides(uint32_t sides);          // SetRenderState 4: the sides of triangles that are drawn
void setAddress(uint32_t stage, uint32_t mode);     // SetRenderState 6 and 7: beside a texture

void settle();                          // until the helper has done everything
void helpUntil(bool (*done)());

}
