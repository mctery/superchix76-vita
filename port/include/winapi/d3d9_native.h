#ifndef WINAPI_D3D9_NATIVE_H_
#define WINAPI_D3D9_NATIVE_H_

#include <x86.h>
#include <winapi/types.h>

#include <cstring>
#include <vector>

namespace win32
{

class WinApplication;

}

namespace win32 { namespace d3d9 { namespace bridge
{

using x86::reg32;

bool dumpingFrame();
void setMotionBlurEnhanced(bool on);
void setMsaaSamples(uint32_t samples);

HRESULT setTransform(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD state, const float* matrix);
HRESULT setMaterial(WinApplication* app, x86::CPU& cpu, reg32 device, const DWORD* material);
HRESULT setLight(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD index, const DWORD* light);
HRESULT lightEnable(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD index, BOOL enable);
HRESULT setRenderState(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD state, DWORD value);
HRESULT setTextureStageState(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD stage, DWORD type, DWORD value);
HRESULT setSamplerState(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD sampler, DWORD type, DWORD value);
HRESULT setTexture(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD stage, reg32 texture);
HRESULT setVertexDeclaration(WinApplication* app, x86::CPU& cpu, reg32 device, reg32 declaration);
HRESULT setStreamSource(WinApplication* app, x86::CPU& cpu, reg32 device, UINT stream, reg32 buffer, UINT offset,
                        UINT stride);
HRESULT setIndices(WinApplication* app, x86::CPU& cpu, reg32 device, reg32 buffer);
HRESULT drawIndexedPrimitive(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD type, LONG baseVertex,
                             UINT minIndex, UINT vertices, UINT startIndex, UINT count);
HRESULT drawPrimitiveUP(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD type, UINT count, const void* data,
                        UINT stride);
HRESULT setViewport(WinApplication* app, x86::CPU& cpu, reg32 device, const DWORD* viewport);
HRESULT setFVF(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD fvf);
HRESULT clear(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD count, const DWORD* rects, DWORD flags,
              DWORD color, float z, DWORD stencil);
HRESULT beginScene(WinApplication* app, x86::CPU& cpu, reg32 device);
HRESULT endScene(WinApplication* app, x86::CPU& cpu, reg32 device);
HRESULT setRenderTarget(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD index, reg32 surface);
HRESULT setDepthStencilSurface(WinApplication* app, x86::CPU& cpu, reg32 device, reg32 surface);
HRESULT drawFrameVertices(WinApplication* app, x86::CPU& cpu, reg32 device, DWORD type, UINT minIndex, UINT vertices,
                          UINT startIndex, UINT count, const void* data, uint32_t bytes);
HRESULT present(WinApplication* app, x86::CPU& cpu, reg32 device, const void* source, const void* dest, reg32 window,
                reg32 dirtyRegion);
HRESULT passDrawIndexed(WinApplication* app, x86::CPU& cpu, reg32 effect, UINT pass, reg32 device, DWORD type,
                        LONG baseVertex, UINT minIndex, UINT vertices, UINT startIndex, UINT count);

class CallGroup;
extern CallGroup* g_openGroup;

extern uint32_t g_boundOnly;
bool bindingQueuesSlow(const void* slot, reg32 next);
inline bool bindingQueues(const void* slot, reg32 next)
{
    return __builtin_expect(g_boundOnly == 0, 1) || bindingQueuesSlow(slot, next);
}
bool textureQueuesSlow(DWORD stage, reg32 texture);
bool effectTextureQueuesSlow(reg32 effect, reg32 handle, reg32 texture);

class CallGroup
{
    static const HRESULT D3D_OK = 0;

public:
    CallGroup(WinApplication* app, x86::CPU& cpu);
    ~CallGroup() { queue(); }

    HRESULT setInt(reg32 effect, reg32 handle, x86::sreg32 value)
    {
        if (uint32_t* e = effectEntry(KindInt, effect, handle, 1))
        {
            e[0] = reg32(value);
            return D3D_OK;
        }
        return effectSetIntAtOnce(effect, handle, value);
    }
    HRESULT setFloat(reg32 effect, reg32 handle, float value)
    {
        if (uint32_t* e = effectEntry(KindFloat, effect, handle, 1))
        {
            memcpy(e, &value, 4);
            return D3D_OK;
        }
        return effectSetFloatAtOnce(effect, handle, value);
    }
    HRESULT setVector(reg32 effect, reg32 handle, const float* vector)
    {
        if (uint32_t* e = vector ? effectEntry(KindVector, effect, handle, 4) : nullptr)
        {
            memcpy(e, vector, 16);
            return D3D_OK;
        }
        return effectSetVectorAtOnce(effect, handle, vector);
    }
    HRESULT setVectorArray(reg32 effect, reg32 handle, const float* vectors, UINT count)
    {
        if (uint32_t* e = vectors && count <= 64 ? effectEntry(KindVectorArray, effect, handle, count * 4) : nullptr)
        {
            memcpy(e, vectors, count * 16);
            return D3D_OK;
        }
        return effectSetVectorArrayAtOnce(effect, handle, vectors, count);
    }
    HRESULT setMatrix(reg32 effect, reg32 handle, const float* matrix)
    {
        if (uint32_t* e = matrix ? effectEntry(KindMatrix, effect, handle, 16) : nullptr)
        {
            memcpy(e, matrix, 64);
            return D3D_OK;
        }
        return effectSetMatrixAtOnce(effect, handle, matrix);
    }
    HRESULT setMatrixProduct(reg32 effect, reg32 handle, const float* a, const float* b, const float* c)
    {
        if (uint32_t* e = effectEntry(KindProduct, effect, handle, c ? 49 : 33))
        {
            e[0] = m_fpscr;
            memcpy(e + 1, a, 64);
            memcpy(e + 17, b, 64);
            if (c)
                memcpy(e + 33, c, 64);
            return D3D_OK;
        }
        return effectSetMatrixProductAtOnce(effect, handle, a, b, c);
    }
    HRESULT setEffectTexture(reg32 effect, reg32 handle, reg32 texture)
    {
        if (uint32_t* e = __builtin_expect(g_boundOnly == 0, 1) || effectTextureQueuesSlow(effect, handle, texture)
                          ? effectEntry(KindEffectTexture, effect, handle, 1) : nullptr)
        {
            e[0] = texture;
            return D3D_OK;
        }
        return effectSetTextureAtOnce(effect, handle, texture);
    }
    HRESULT setRenderState(reg32 device, DWORD state, DWORD value)
    {
        if (uint32_t* e = device == m_device ? entry(KindRenderState, device, state, 1) : nullptr)
        {
            e[0] = value;
            return D3D_OK;
        }
        return setRenderStateAtOnce(device, state, value);
    }
    HRESULT setTexture(reg32 device, DWORD stage, reg32 texture)
    {
        if (uint32_t* e = device == m_device && (__builtin_expect(g_boundOnly == 0, 1)
                                                 || textureQueuesSlow(stage, texture))
                          ? entry(KindDeviceTexture, device, stage, 1) : nullptr)
        {
            e[0] = texture;
            return D3D_OK;
        }
        return setTextureAtOnce(device, stage, texture);
    }
    HRESULT setTransform(reg32 device, DWORD state, const float* matrix)
    {
        if (uint32_t* e = device == m_device && matrix ? entry(KindTransform, device, state, 16) : nullptr)
        {
            memcpy(e, matrix, 64);
            return D3D_OK;
        }
        return setTransformAtOnce(device, state, matrix);
    }
    void queue();

    enum Kind : uint32_t
    {
        KindInt, KindFloat, KindVector, KindVectorArray, KindMatrix, KindProduct, KindEffectTexture, KindRenderState,
        KindDeviceTexture, KindTransform
    };
    enum { ReserveWords = 128 };

private:
    uint32_t* entry(Kind kind, reg32 target, reg32 index, uint32_t words)
    {
        if (__builtin_expect(!m_queued, 0))
            return nullptr;
        if (__builtin_expect(m_size + 3 + words > m_capacity, 0))
            open(3 + words);
        uint32_t* e = m_ring + m_size;
        e[0] = kind | words << 8;
        e[1] = target;
        e[2] = index;
        m_size += 3 + words;
        ++m_count;
        return e + 3;
    }
    void open(uint32_t words);
    uint32_t* effectEntry(Kind kind, reg32 effect, reg32 handle, uint32_t words)
    {
        return handle < 0x10000 ? entry(kind, effect, handle, words) : nullptr;
    }
    HRESULT effectSetIntAtOnce(reg32 effect, reg32 handle, x86::sreg32 value);
    HRESULT effectSetFloatAtOnce(reg32 effect, reg32 handle, float value);
    HRESULT effectSetVectorAtOnce(reg32 effect, reg32 handle, const float* vector);
    HRESULT effectSetVectorArrayAtOnce(reg32 effect, reg32 handle, const float* vectors, UINT count);
    HRESULT effectSetMatrixAtOnce(reg32 effect, reg32 handle, const float* matrix);
    HRESULT effectSetMatrixProductAtOnce(reg32 effect, reg32 handle, const float* a, const float* b, const float* c);
    HRESULT effectSetTextureAtOnce(reg32 effect, reg32 handle, reg32 texture);
    HRESULT setRenderStateAtOnce(reg32 device, DWORD state, DWORD value);
    HRESULT setTextureAtOnce(reg32 device, DWORD stage, reg32 texture);
    HRESULT setTransformAtOnce(reg32 device, DWORD state, const float* matrix);

    WinApplication* m_app;
    x86::CPU& m_cpu;
    bool m_queued;
    reg32 m_device;
    uint32_t m_fpscr;
    uint32_t m_size = 0;
    uint32_t m_count = 0;
    uint32_t* m_ring = nullptr;
    uint32_t m_capacity = 0;
};

HRESULT effectSetInt(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, x86::sreg32 value);
HRESULT effectSetFloat(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, float value);
HRESULT effectSetVector(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, const float* vector);
HRESULT effectSetVectorArray(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, const float* vectors,
                             UINT count);
HRESULT effectSetMatrix(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, const float* matrix);
HRESULT effectSetMatrixArray(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, const float* matrices,
                             UINT count);
HRESULT effectSetMatrixProduct(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, const float* a,
                               const float* b, const float* c);
HRESULT effectSetTexture(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, reg32 texture);
HRESULT effectBegin(WinApplication* app, x86::CPU& cpu, reg32 effect, UINT* passes, DWORD flags);
HRESULT effectPass(WinApplication* app, x86::CPU& cpu, reg32 effect, UINT pass);
HRESULT effectEnd(WinApplication* app, x86::CPU& cpu, reg32 effect);

void callGuest(WinApplication* app, x86::CPU& cpu, reg32 address);
void callNative(WinApplication* app, x86::CPU& cpu, reg32 address, void (*run)(WinApplication*, x86::CPU&),
                uint32_t args, uint8_t registers);
void setCallRegisters(uint8_t mask);

enum Method : uint8_t
{
    MethodSetTransform, MethodSetMaterial, MethodSetLight, MethodLightEnable, MethodSetRenderState,
    MethodSetTexture, MethodSetVertexDeclaration, MethodSetStreamSource, MethodSetIndices,
    MethodDrawIndexedPrimitive, MethodDrawPrimitiveUP, MethodEffectSetInt, MethodEffectSetFloat, MethodEffectSetVector,
    MethodEffectSetVectorArray, MethodEffectSetMatrix, MethodEffectSetMatrixArray, MethodEffectSetTexture,
    MethodEffectBegin, MethodEffectPass, MethodEffectEnd, MethodGuestCall, MethodCount
};

const char* methodName(uint8_t method);

struct Capture
{
    enum Mode
    {
        Record,
        Replay
    };

    struct Call
    {
        uint32_t first;
        uint32_t count;
        uint8_t method;
        HRESULT result;
        uint32_t output;
        uint32_t cpu;
    };

    Mode mode = Record;
    bool guestCalls = true;
    bool frameVertices = false;
    bool natives = false;
    std::vector<uint32_t> words;
    std::vector<Call> calls;
    std::vector<x86::CPU> cpus;
    uint32_t next = 0;
    uint32_t replayed = 0;
    bool differs = false;
    uint32_t differingCall = 0;
    uint8_t expected = MethodCount, got = MethodCount;
    uint32_t differingWord = 0;
    uint32_t expectedWord = 0, gotWord = 0;
    std::vector<uint32_t> gotWords;
    bool continueAfterDifference = false;
    uint32_t differingCalls = 0;
    std::vector<uint32_t> differingByMethod;

    void clear();
};

void begin(Capture& capture, Capture::Mode mode);
void end();
bool capturing();
bool capturingCalls();

enum { CalloutCount = 16 };
reg32 calloutAddress(uint32_t index);
void setCalloutTarget(uint32_t index, reg32 target);

void init(WinApplication* app);

enum DeferMode
{
    DeferOff,
    DeferThread,
    DeferInline
};

void configureDeferral(DeferMode mode, bool frame, int core, int priority);
bool deferBegin(WinApplication* app, x86::CPU& cpu, reg32 device);
void deferEnd();

extern bool g_deferPending;
void drainSlow(reg32 site);
inline void drain(reg32 site = 0)
{
    if (__builtin_expect(g_deferPending, 0))
        drainSlow(site);
}
void afterDirect();

enum { DeferOpCount = 40, DeferSiteCount = 8 };

struct DeferStats
{
    uint32_t windows, calls, words, fallbacks;
    uint32_t drains, windowDrains;
    uint64_t waitUs, runUs;
    uint32_t mismatches, passes;
    uint32_t deletes;
    uint32_t errors[DeferOpCount];
    HRESULT errorCodes[DeferOpCount];
    struct Site { reg32 address; uint32_t count, us; };
    Site sites[DeferSiteCount];
    uint32_t records[DeferOpCount];
    uint32_t compactCalls;
};
DeferStats takeDeferStats();
const char* deferOpName(uint32_t op);
const char* drainSiteName(reg32 address);

namespace effect
{

HRESULT setInt(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, x86::sreg32 value);
HRESULT setFloat(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, float value);
HRESULT setVector(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, const float* vector);
HRESULT setVectorArray(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, const float* vectors,
                       UINT count);
HRESULT setMatrix(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, const float* matrix);
HRESULT setMatrixArray(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, const float* matrices,
                       UINT count);
HRESULT setTexture(WinApplication* app, x86::CPU& cpu, reg32 effect, reg32 handle, reg32 texture);
HRESULT setProduct(reg32 effect, reg32 handle, const float* const* matrices, UINT count, uint32_t fpscr);
UINT passCount(reg32 effect);
enum : uint32_t { ParamHandleBase = 0x1000, ParamHandleCount = 64 };
enum : uint8_t { ParamFloat, ParamInt, ParamTexture, ParamNone = 0xff };
const uint8_t* paramTypes(reg32 effect);
const void* textureSlot(reg32 effect, reg32 handle);
void boundOnlySlots(const std::vector<const void*>& values, std::vector<const void*>& slots);
HRESULT checkPass(reg32 effect, UINT pass);
HRESULT begin(WinApplication* app, x86::CPU& cpu, reg32 effect, UINT* passes, DWORD flags);
HRESULT pass(WinApplication* app, x86::CPU& cpu, reg32 effect, UINT pass);
HRESULT end(WinApplication* app, x86::CPU& cpu, reg32 effect);

}

bool surfaceDesc(WinApplication* app, x86::CPU& cpu, reg32 surface, DWORD* desc, HRESULT& result);
bool textureLevelDesc(WinApplication* app, x86::CPU& cpu, reg32 texture, UINT level, DWORD* desc, HRESULT& result);

void matrixMultiply(const float* a, const float* b, float* out);
void vec4Transform(const float* v, const float* m, float* out);

}}}

#endif
