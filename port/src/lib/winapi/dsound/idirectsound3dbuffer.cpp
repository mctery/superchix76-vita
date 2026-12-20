#include <winapi/dsound/idirectsound3dbuffer.h>
#include <winapi/dsound/idirectsound.h>
#include <winapi/wrapper.h>
#include <lib/audio.h>
#include <cstring>

namespace win32 { namespace dsound
{

void releaseBuffer(WinApplication* app, AudioBuffer* buffer)
{
    if (buffer->release())
        app->freeResource(buffer->getResourceIndex());
}

// ---- IDirectSound3DBuffer ------------------------------------------------------------------------------------------

x86::reg32 IDirectSound3DBuffer::s_vtable = 0;

IDirectSound3DBuffer::IDirectSound3DBuffer(AudioBuffer* buffer)
    :   IUnknown(IID_IDirectSound3DBuffer)
{
    m_vtable = s_vtable;
    m_resource = buffer;
    buffer->acquire();
}

AudioBuffer* IDirectSound3DBuffer::buffer() const
{
    return static_cast<AudioBuffer*>(m_resource);
}

ULONG IDirectSound3DBuffer::Release(WinApplication* app, x86::CPU& cpu)
{
    if (m_refCount == 1)
        releaseBuffer(app, buffer());
    return IUnknown::Release(app, cpu);
}

#define SPATIAL                                             \
    RC_USE(app);                                            \
    RC_USE(cpu);                                            \
    pf::LockGuard guard(buffer()->device()->mutex());       \
    AudioSpatial& spatial = buffer()->spatial()

HRESULT IDirectSound3DBuffer::GetMaxDistance(WinApplication* app, x86::CPU& cpu, float* value)
{
    SPATIAL;
    *value = spatial.maximum;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::GetMinDistance(WinApplication* app, x86::CPU& cpu, float* value)
{
    SPATIAL;
    *value = spatial.minimum;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::GetMode(WinApplication* app, x86::CPU& cpu, DWORD* mode)
{
    SPATIAL;
    *mode = spatial.mode;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::GetPosition(WinApplication* app, x86::CPU& cpu, float* position)
{
    SPATIAL;
    memcpy(position, spatial.position, sizeof(spatial.position));
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::GetVelocity(WinApplication* app, x86::CPU& cpu, float* velocity)
{
    SPATIAL;
    memcpy(velocity, spatial.velocity, sizeof(spatial.velocity));
    return DS_OK;
}

// DS3DBUFFER: size, position, velocity, inside and outside cone angle, cone direction, outside volume, minimum and
// maximum distance, mode.
HRESULT IDirectSound3DBuffer::GetAllParameters(WinApplication* app, x86::CPU& cpu, DWORD* p)
{
    SPATIAL;
    memcpy(p + 1, spatial.position, 12);
    memcpy(p + 4, spatial.velocity, 12);
    p[7] = p[8] = 360;
    p[9] = p[10] = 0;
    const float one = 1.0f;
    memcpy(p + 11, &one, 4);
    p[12] = 0;
    memcpy(p + 13, &spatial.minimum, 4);
    memcpy(p + 14, &spatial.maximum, 4);
    p[15] = spatial.mode;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::SetAllParameters(WinApplication* app, x86::CPU& cpu, const DWORD* p, DWORD apply)
{
    SPATIAL;
    RC_USE(apply);
    memcpy(spatial.position, p + 1, 12);
    memcpy(spatial.velocity, p + 4, 12);
    memcpy(&spatial.minimum, p + 13, 4);
    memcpy(&spatial.maximum, p + 14, 4);
    spatial.mode = p[15];
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::GetFloat(WinApplication* app, x86::CPU& cpu, float* value)
{
    RC_USE(app);
    RC_USE(cpu);
    *value = 0.0f;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::GetConeAngles(WinApplication* app, x86::CPU& cpu, DWORD* inside, DWORD* outside)
{
    RC_USE(app);
    RC_USE(cpu);
    *inside = *outside = 360;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::SetCone1(WinApplication*, x86::CPU&, DWORD, DWORD)                { return DS_OK; }
HRESULT IDirectSound3DBuffer::SetCone2(WinApplication*, x86::CPU&, DWORD, DWORD, DWORD)         { return DS_OK; }
HRESULT IDirectSound3DBuffer::SetCone3(WinApplication*, x86::CPU&, DWORD, DWORD, DWORD, DWORD)  { return DS_OK; }

HRESULT IDirectSound3DBuffer::SetMaxDistance(WinApplication* app, x86::CPU& cpu, float distance, DWORD apply)
{
    SPATIAL;
    RC_USE(apply);
    spatial.maximum = distance;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::SetMinDistance(WinApplication* app, x86::CPU& cpu, float distance, DWORD apply)
{
    SPATIAL;
    RC_USE(apply);
    spatial.minimum = distance > 1.0e-4f ? distance : 1.0e-4f;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::SetMode(WinApplication* app, x86::CPU& cpu, DWORD mode, DWORD apply)
{
    SPATIAL;
    RC_USE(apply);
    if (mode > AudioSpatial::Disabled)
        return DSERR_INVALIDPARAM;
    spatial.mode = mode;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::SetPosition(WinApplication* app, x86::CPU& cpu, float x, float y, float z, DWORD apply)
{
    SPATIAL;
    RC_USE(apply);
    spatial.position[0] = x;
    spatial.position[1] = y;
    spatial.position[2] = z;
    return DS_OK;
}

HRESULT IDirectSound3DBuffer::SetVelocity(WinApplication* app, x86::CPU& cpu, float x, float y, float z, DWORD apply)
{
    SPATIAL;
    RC_USE(apply);
    spatial.velocity[0] = x;
    spatial.velocity[1] = y;
    spatial.velocity[2] = z;
    return DS_OK;
}

x86::reg32 IDirectSound3DBuffer::init(WinApplication* app, x86::reg32 memblockIndex, x86::reg8* memBlock)
{
    x86::reg32* vtable = reinterpret_cast<x86::reg32*>(memBlock);
    s_vtable = memblockIndex;
    vtable[0] = 0x400000;       // IUnknown_QueryInterface
    vtable[1] = 0x400001;       // IUnknown_AddRef
#define METHOD(slot, name)                                                                                              \
    app->registerMethod(0x400150 + slot, {"IDirectSound3DBuffer::" #name,                                               \
                        &Wrapper<decltype(&IDirectSound3DBuffer::name), &IDirectSound3DBuffer::name>::stdcall});        \
    vtable[slot] = 0x400150 + slot
    METHOD(2, Release);
    METHOD(3, GetAllParameters);
    METHOD(4, GetConeAngles);
    METHOD(5, GetVelocity);     // GetConeOrientation: a vector
    METHOD(6, GetFloat);        // GetConeOutsideVolume
    METHOD(7, GetMaxDistance);
    METHOD(8, GetMinDistance);
    METHOD(9, GetMode);
    METHOD(10, GetPosition);
    METHOD(11, GetVelocity);
    METHOD(12, SetAllParameters);
    METHOD(13, SetCone2);       // SetConeAngles
    METHOD(14, SetCone3);       // SetConeOrientation
    METHOD(15, SetCone1);       // SetConeOutsideVolume
    METHOD(16, SetMaxDistance);
    METHOD(17, SetMinDistance);
    METHOD(18, SetMode);
    METHOD(19, SetPosition);
    METHOD(20, SetVelocity);
#undef METHOD
    return 21 * sizeof(x86::reg32);
}

// ---- IDirectSoundNotify --------------------------------------------------------------------------------------------

x86::reg32 IDirectSoundNotify::s_vtable = 0;

IDirectSoundNotify::IDirectSoundNotify(AudioBuffer* buffer)
    :   IUnknown(IID_IDirectSoundNotify)
{
    m_vtable = s_vtable;
    m_resource = buffer;
    buffer->acquire();
}

ULONG IDirectSoundNotify::Release(WinApplication* app, x86::CPU& cpu)
{
    if (m_refCount == 1)
        releaseBuffer(app, static_cast<AudioBuffer*>(m_resource));
    return IUnknown::Release(app, cpu);
}

HRESULT IDirectSoundNotify::SetNotificationPositions(WinApplication* app, x86::CPU& cpu, DWORD count, const DWORD* positions)
{
    RC_USE(app);
    RC_USE(cpu);
    std::vector<AudioNotification> notifications(count);
    for (DWORD i = 0; i < count; ++i)
        notifications[i] = AudioNotification{ positions[2 * i], positions[2 * i + 1] };
    static_cast<AudioBuffer*>(m_resource)->setNotifications(notifications);
    return DS_OK;
}

x86::reg32 IDirectSoundNotify::init(WinApplication* app, x86::reg32 memblockIndex, x86::reg8* memBlock)
{
    x86::reg32* vtable = reinterpret_cast<x86::reg32*>(memBlock);
    app->registerMethod(0x400141, {"IDirectSoundNotify::Release",
                        &Wrapper<decltype(&IDirectSoundNotify::Release), &IDirectSoundNotify::Release>::stdcall});
    app->registerMethod(0x400142, {"IDirectSoundNotify::SetNotificationPositions",
                        &Wrapper<decltype(&IDirectSoundNotify::SetNotificationPositions), &IDirectSoundNotify::SetNotificationPositions>::stdcall});
    s_vtable = memblockIndex;
    vtable[0] = 0x400000;
    vtable[1] = 0x400001;
    vtable[2] = 0x400141;
    vtable[3] = 0x400142;
    return 4 * sizeof(x86::reg32);
}

}}
