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

void showChanges(win32::WinApplication* app, x86::CPU& cpu);

void hide(bool hidden);

struct Shown { uint32_t pictures, waited; };
Shown shown();

uint32_t picturesSoFar();
int helperThread();
void logShared();

struct Vertex
{
    float       x, y, z, rhw;
    uint32_t    diffuse, specular;
    float       uv[2][2];
};

enum : uint32_t
{
    MaxVertices     = 35000,
    MaxIndices      = 105000
};

void toGame(float& x, float& y);

uint32_t sceneNumber();

bool drawing();
bool beginList(const uint32_t* description, Vertex*& vertices, uint16_t*& indices);
void endList(uint32_t vertices, uint32_t indices);
bool beginMesh(const uint32_t* description);
void endMesh(const sc76::native::Mesh& mesh);
void setSides(uint32_t sides);
void setAddress(uint32_t stage, uint32_t mode);

void settle();
void helpUntil(bool (*done)());

}
