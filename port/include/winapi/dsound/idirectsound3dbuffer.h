#ifndef DSOUND_IDIRECTSOUND3DBUFFER_H_
#define DSOUND_IDIRECTSOUND3DBUFFER_H_

#include <winapi/com.h>

namespace win32
{

class AudioBuffer;

namespace dsound
{

DEFINE_GUID(IID_IDirectSound3DBuffer, 0x279AFA86,0x4981,0x11CE,0xA5,0x21,0x00,0x20,0xAF,0x0B,0xE5,0x60);
DEFINE_GUID(IID_IDirectSoundNotify, 0xB0210783,0x89CD,0x11D0,0xAF,0x08,0x00,0xA0,0xC9,0x25,0xCD,0x16);

// One COM object less uses the buffer; the last one frees it.
void releaseBuffer(WinApplication* app, AudioBuffer* buffer);

// The place of a sound (lib/audio.h). Settings apply from the next mixed block on, deferred or not. Sound cones are
// accepted and not heard.
class IDirectSound3DBuffer : public com::IUnknown
{
public:
    explicit IDirectSound3DBuffer(AudioBuffer* buffer);

    static x86::reg32 init(WinApplication* app, x86::reg32 memblockIndex, x86::reg8* memBlock);

private:
    AudioBuffer* buffer() const;
    ULONG Release(WinApplication* app, x86::CPU& cpu);
    HRESULT GetFloat(WinApplication* app, x86::CPU& cpu, float* value);
    HRESULT GetMaxDistance(WinApplication* app, x86::CPU& cpu, float* value);
    HRESULT GetMinDistance(WinApplication* app, x86::CPU& cpu, float* value);
    HRESULT GetMode(WinApplication* app, x86::CPU& cpu, DWORD* mode);
    HRESULT GetPosition(WinApplication* app, x86::CPU& cpu, float* position);
    HRESULT GetVelocity(WinApplication* app, x86::CPU& cpu, float* velocity);
    HRESULT GetAllParameters(WinApplication* app, x86::CPU& cpu, DWORD* parameters);
    HRESULT SetAllParameters(WinApplication* app, x86::CPU& cpu, const DWORD* parameters, DWORD apply);
    HRESULT GetConeAngles(WinApplication* app, x86::CPU& cpu, DWORD* inside, DWORD* outside);
    HRESULT SetCone2(WinApplication* app, x86::CPU& cpu, DWORD a, DWORD b, DWORD apply);
    HRESULT SetCone3(WinApplication* app, x86::CPU& cpu, DWORD x, DWORD y, DWORD z, DWORD apply);
    HRESULT SetCone1(WinApplication* app, x86::CPU& cpu, DWORD volume, DWORD apply);
    HRESULT SetMaxDistance(WinApplication* app, x86::CPU& cpu, float distance, DWORD apply);
    HRESULT SetMinDistance(WinApplication* app, x86::CPU& cpu, float distance, DWORD apply);
    HRESULT SetMode(WinApplication* app, x86::CPU& cpu, DWORD mode, DWORD apply);
    HRESULT SetPosition(WinApplication* app, x86::CPU& cpu, float x, float y, float z, DWORD apply);
    HRESULT SetVelocity(WinApplication* app, x86::CPU& cpu, float x, float y, float z, DWORD apply);

    static x86::reg32 s_vtable;
};

class IDirectSoundNotify : public com::IUnknown
{
public:
    explicit IDirectSoundNotify(AudioBuffer* buffer);

    static x86::reg32 init(WinApplication* app, x86::reg32 memblockIndex, x86::reg8* memBlock);

private:
    ULONG Release(WinApplication* app, x86::CPU& cpu);
    HRESULT SetNotificationPositions(WinApplication* app, x86::CPU& cpu, DWORD count, const DWORD* positions);

    static x86::reg32 s_vtable;
};

}}

#endif
