#ifndef PLATFORM_RENDER_H_
#define PLATFORM_RENDER_H_

#include <platform/texture.h>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace pf { namespace render {

using texture::Format;

struct Resource
{
    uint32_t lastUse = 0;
};

struct TextureDesc
{
    Format      format;
    uint8_t     levels;
    bool        cube;
    bool        target;
    uint16_t    width, height;
    bool        linear = false;
};

struct TextureStorage : Resource
{
    TextureDesc desc;
    std::atomic<uint32_t> uploads{0};
    std::atomic<uint8_t> levelAlpha[16] = {};
};

struct DepthStorage : Resource
{
    uint16_t    width, height;
};

struct BufferStorage : Resource
{
    uint32_t    size;
    void*       data;
    std::atomic<uint32_t> writes{0};
    uint32_t    alphaWrites = ~0u;
    uint16_t    alphaStride = 0, alphaOffset = 0;
    uint8_t     alpha = 0, alphaScans = 0;
};

enum VertexProgram : uint8_t
{
    VpFixed,
    VpFixedScreen,
    VpWorld,
    VpWorldProjected,
    VpWorldHeadlight,
    VpWorldReflect,
    VpWorldHeadlightReflect,
    VpWorldBone,
    VpCar,
    VpFilter,
    VpClear,
    VpCount
};

enum FragmentProgram : uint8_t
{
    FpFixedColor,
    FpFixedTexture,
    FpFixedProjected,
    FpWorld,
    FpWorldProjected,
    FpWorldHeadlight,
    FpWorldReflect,
    FpWorldHeadlightReflect,
    FpWorldBone,
    FpCar,
    FpFilter1,
    FpFilter2,
    FpFilter3,
    FpFilter4,
    FpClear,
    FpCount
};

struct FixedVertexConstants
{
    float wvp[16];
    float screen[4];
    float texMatrix[16];
    float texPad[4];
    float diffuseMask[4];
    float factorMask[4];
    float factor[4];
};

struct WorldVertexConstants
{
    float wvp[16];
    float textureOffset[4];
};

struct WorldHeadlightVertexConstants
{
    float wvp[16];
    float headlightWvp[16];
    float textureOffset[4];
};

struct WorldReflectVertexConstants
{
    float wvp[16];
};

struct WorldHeadlightReflectVertexConstants
{
    float wvp[16];
    float headlightWvp[16];
};

struct WorldBoneVertexConstants
{
    float wvp[16];
    float localEyePos[4];
    float harmonic[40];
    float diffuseMin[4];
    float diffuseRange[4];
    float bones[256];
};

struct CarVertexConstants
{
    float wvp[16];
    float worldView[16];
    float localEyePos[4];
    float harmonic[40];
    float diffuseMin[4];
    float diffuseRange[4];
    float specularMin[4];
    float specularRange[4];
    float powers[4];
};

struct FixedFragmentConstants
{
    float alphaTest[4];
    float textureMask[4];
    float scale[4];
    float addMask[4];
};

struct WorldFragmentConstants
{
    float alphaTest[4];
};

struct WorldHeadlightFragmentConstants
{
    float alphaTest[4];
    float headlightColor[4];
};

struct CarFragmentConstants
{
    float alphaTest[4];
    float envmapMin[4];
    float envmapRange[4];
};

struct FilterFragmentConstants
{
    float alphaTest[4];
    float weights[16];
    float blendFactor[4];
};

struct ClearFragmentConstants
{
    float alphaTest[4];
    float color[4];
};

struct UniformField
{
    const char* name;
    uint16_t    offset;
    uint16_t    count;
};

enum Usage : uint8_t
{
    UsagePosition,
    UsageNormal,
    UsageColor,
    UsageTex0,
    UsageTex1,
    UsageTex2,
    UsageTex3,
    UsageWeight,
    UsageIndices,
    UsageCount
};

struct VertexProgramInfo
{
    const char*         name;
    uint16_t            constantFloats;
    uint8_t             fieldCount;
    const UniformField* fields;
};

struct FragmentProgramInfo
{
    const char*         name;
    uint16_t            constantFloats;
    uint8_t             fieldCount;
    const UniformField* fields;
    uint8_t             samplers;
    uint16_t            blendFactor;
};

enum FactorOutput : uint8_t
{
    FactorNone,
    FactorColor,
    FactorAlpha,
    FactorScale,
    FactorAlphaMask,
    FactorCount
};
const char* factorSuffix(FactorOutput output);

const VertexProgramInfo& vertexProgram(VertexProgram program);
const FragmentProgramInfo& fragmentProgram(FragmentProgram program);
const char* inputName(Usage usage);

enum ElementType : uint8_t
{
    TypeFloat1,
    TypeFloat2,
    TypeFloat3,
    TypeFloat4,
    TypeColor,
    TypeUByte4,
    TypeShort2,
    TypeShort4,
    TypeUByte4N,
    TypeCount
};

struct VertexElement
{
    uint8_t     usage;
    uint8_t     type;
    uint16_t    offset;
};

enum
{
    MaxVertexElements = 12
};

struct VertexLayout
{
    uint16_t        stride;
    uint8_t         count;
    bool            positionT;
    VertexElement   elements[MaxVertexElements];
};

uint8_t registerLayout(const VertexLayout& layout);
const VertexLayout& layout(uint8_t id);

enum
{
    MaxSamplers = 4
};

enum Address : uint8_t
{
    AddressWrap,
    AddressClamp,
    AddressMirror
};

enum Mip : uint8_t
{
    MipNone,
    MipPoint,
    MipLinear
};

struct Sampler
{
    uint8_t addressU;
    uint8_t addressV;
    uint8_t filter;
    uint8_t mip;
};

enum Primitive : uint8_t
{
    PrimitiveTriangles,
    PrimitiveStrip,
    PrimitiveFan
};

struct DrawState
{
    const TextureStorage*   textures[MaxSamplers];
    Sampler                 samplers[MaxSamplers];
    uint8_t                 vertexProgram;
    uint8_t                 fragmentProgram;
    uint8_t                 layout;
    uint8_t                 primitive;
    uint8_t                 blendEnable;
    uint8_t                 srcBlend;
    uint8_t                 dstBlend;
    uint8_t                 colorMask;
    uint8_t                 alphaTest;
    uint8_t                 depthEnable;
    uint8_t                 depthWrite;
    uint8_t                 depthFunc;
    uint8_t                 cullMode;
    uint8_t                 factorOutput;
    uint8_t                 pad[2];
};

struct Viewport
{
    float x, y, width, height;
    float minZ, maxZ;
};

enum : uint32_t
{
    NoConstants = 0xffffffffu
};

struct DrawCall
{
    DrawState       state;
    uint32_t        vertexConstants;
    uint32_t        fragmentConstants;
    const void*     vertices;
    const uint16_t* indices;
    uint32_t        count;
    uint32_t        vertexCount;
    uint16_t        viewport;
};

struct Target
{
    const TextureStorage*   color;
    uint8_t                 face;
    const DepthStorage*     depth;
};

struct Scene
{
    Target      target;
    uint16_t    width, height;
    uint32_t    firstDraw, drawCount;
    bool        depthCleared;
    float       clearDepth;
};

struct Frame
{
    uint32_t    index;
    uint16_t    width, height;

    Scene*      scenes;
    uint32_t    sceneCount, sceneCapacity;
    DrawCall*   draws;
    uint32_t    drawCount, drawCapacity;
    Viewport*   viewports;
    uint32_t    viewportCount, viewportCapacity;
    float*      constants;
    uint32_t    constantCount, constantCapacity;
    uint8_t*    vertices;
    uint32_t    vertexBytes, vertexCapacity;

    void        (*resolve)(Frame& frame);
    const uint32_t* commands;
    uint32_t    commandCount;
    bool        uploads;
    uint8_t     msaaSamples;
    uint32_t    inputUs;
    uint32_t    showAt;
};

uint8_t minAlpha(const TextureStorage& texture);

float* allocateConstants(Frame& frame, uint32_t count, uint32_t* offset);
void* allocateVertices(Frame& frame, uint32_t bytes);

inline bool operator==(const DrawState& a, const DrawState& b)
{
    return __builtin_memcmp(&a, &b, sizeof(DrawState)) == 0;
}

}}

#endif
