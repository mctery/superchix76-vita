#include <winapi/dsound/idirectsound3dlistener.h>
#include <winapi/dsound/idirectsoundbuffer.h>
#include <winapi/dsound/idirectsound.h>
#include <winapi/wrapper.h>
#include <lib/audio.h>
#include <cstring>

// The one listener of the audio device (lib/audio.h). Settings apply from the next mixed block on, deferred or not.

namespace win32 { namespace dsound
{

x86::reg32 IDirectSound3DListener::s_iDirectSound3DListenerVtable = 0;

DEFINE_GUID(IID_IDirectSound3DListener, 0x279AFA84,0x4981,0x11CE,0xA5,0x21,0x00,0x20,0xAF,0x0B,0xE5,0x60);

struct IDirectSound3DListener::D3DVECTOR { float v[3]; };
struct IDirectSound3DListener::DS3DLISTENER
{
    DWORD size;
    float position[3], velocity[3], front[3], top[3], distanceFactor, rolloffFactor, dopplerFactor;
};

IDirectSound3DListener::IDirectSound3DListener(IDirectSoundBuffer* owner)
    :   IUnknown(IID_IDirectSound3DListener)
{
    m_vtable = s_iDirectSound3DListenerVtable;
    m_resource = owner->buffer()->device();
}

#define LISTENER                                                    \
    RC_USE(app);                                                    \
    RC_USE(cpu);                                                    \
    AudioDevice* device = static_cast<AudioDevice*>(m_resource);    \
    pf::LockGuard guard(device->mutex());                           \
    AudioListener& listener = device->listener()
#define SETTER LISTENER; RC_USE(dwApply)

HRESULT IDirectSound3DListener::GetAllParameters(WinApplication* app, x86::CPU& cpu, LPDS3DLISTENER lpListener)
{
    LISTENER;
    memcpy(lpListener->position, &listener, sizeof(listener));
    return DS_OK;
}

HRESULT IDirectSound3DListener::GetDistanceFactor(WinApplication* app, x86::CPU& cpu, LPD3DVALUE lpflDistanceFactor)
{
    LISTENER;
    *lpflDistanceFactor = listener.distanceFactor;
    return DS_OK;
}

HRESULT IDirectSound3DListener::GetDopplerFactor(WinApplication* app, x86::CPU& cpu, LPD3DVALUE lpflDopplerFactor)
{
    LISTENER;
    *lpflDopplerFactor = listener.dopplerFactor;
    return DS_OK;
}

HRESULT IDirectSound3DListener::GetOrientation(WinApplication* app, x86::CPU& cpu, LPD3DVECTOR lpvOrientFront, LPD3DVECTOR lpvOrientTop)
{
    LISTENER;
    memcpy(lpvOrientFront, listener.front, 12);
    memcpy(lpvOrientTop, listener.top, 12);
    return DS_OK;
}

HRESULT IDirectSound3DListener::GetPosition(WinApplication* app, x86::CPU& cpu, LPD3DVECTOR lpvPosition)
{
    LISTENER;
    memcpy(lpvPosition, listener.position, 12);
    return DS_OK;
}

HRESULT IDirectSound3DListener::GetRolloffFactor(WinApplication* app, x86::CPU& cpu, LPD3DVALUE lpflRolloffFactor)
{
    LISTENER;
    *lpflRolloffFactor = listener.rolloffFactor;
    return DS_OK;
}

HRESULT IDirectSound3DListener::GetVelocity(WinApplication* app, x86::CPU& cpu, LPD3DVECTOR lpvVelocity)
{
    LISTENER;
    memcpy(lpvVelocity, listener.velocity, 12);
    return DS_OK;
}

HRESULT IDirectSound3DListener::SetAllParameters(WinApplication* app, x86::CPU& cpu, LPCDS3DLISTENER lpcListener, DWORD dwApply)
{
    SETTER;
    memcpy(reinterpret_cast<void*>(&listener), lpcListener->position, sizeof(listener));
    return DS_OK;
}

HRESULT IDirectSound3DListener::SetDistanceFactor(WinApplication* app, x86::CPU& cpu, D3DVALUE flDistanceFactor, DWORD dwApply)
{
    SETTER;
    listener.distanceFactor = flDistanceFactor;
    return DS_OK;
}

HRESULT IDirectSound3DListener::SetDopplerFactor(WinApplication* app, x86::CPU& cpu, D3DVALUE flDopplerFactor, DWORD dwApply)
{
    SETTER;
    listener.dopplerFactor = flDopplerFactor;
    return DS_OK;
}

HRESULT IDirectSound3DListener::SetOrientation(WinApplication* app, x86::CPU& cpu, D3DVALUE xFront, D3DVALUE yFront, D3DVALUE zFront, D3DVALUE xTop, D3DVALUE yTop, D3DVALUE zTop, DWORD dwApply)
{
    SETTER;
    const float front[3] = { xFront, yFront, zFront }, top[3] = { xTop, yTop, zTop };
    memcpy(listener.front, front, 12);
    memcpy(listener.top, top, 12);
    return DS_OK;
}

HRESULT IDirectSound3DListener::SetPosition(WinApplication* app, x86::CPU& cpu, D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply)
{
    SETTER;
    const float position[3] = { x, y, z };
    memcpy(listener.position, position, 12);
    return DS_OK;
}

HRESULT IDirectSound3DListener::SetRolloffFactor(WinApplication* app, x86::CPU& cpu, D3DVALUE flRolloffFactor, DWORD dwApply)
{
    SETTER;
    listener.rolloffFactor = flRolloffFactor;
    return DS_OK;
}

HRESULT IDirectSound3DListener::SetVelocity(WinApplication* app, x86::CPU& cpu, D3DVALUE x, D3DVALUE y, D3DVALUE z, DWORD dwApply)
{
    SETTER;
    const float velocity[3] = { x, y, z };
    memcpy(listener.velocity, velocity, 12);
    return DS_OK;
}

HRESULT IDirectSound3DListener::CommitDeferredSettings(WinApplication* app, x86::CPU& cpu)
{
    RC_USE(app);
    RC_USE(cpu);
    return DS_OK;
}

x86::reg32 IDirectSound3DListener::init(WinApplication* app, x86::reg32 memblockIndex, x86::reg8* memBlock)
{
    x86::reg32* vtable = reinterpret_cast<x86::reg32*>(memBlock);
    s_iDirectSound3DListenerVtable = memblockIndex;
    vtable[0] = 0x400000;       // IUnknown_QueryInterface
    vtable[1] = 0x400001;       // IUnknown_AddRef
    vtable[2] = 0x400002;       // IUnknown_Release
#define METHOD(slot, name)                                                                                              \
    app->registerMethod(0x400078 + slot, {"IDirectSound3DListener::" #name,                                             \
                        &Wrapper<decltype(&IDirectSound3DListener::name), &IDirectSound3DListener::name>::stdcall});    \
    vtable[slot] = 0x400078 + slot
    METHOD(3, GetAllParameters);
    METHOD(4, GetDistanceFactor);
    METHOD(5, GetDopplerFactor);
    METHOD(6, GetOrientation);
    METHOD(7, GetPosition);
    METHOD(8, GetRolloffFactor);
    METHOD(9, GetVelocity);
    METHOD(10, SetAllParameters);
    METHOD(11, SetDistanceFactor);
    METHOD(12, SetDopplerFactor);
    METHOD(13, SetOrientation);
    METHOD(14, SetPosition);
    METHOD(15, SetRolloffFactor);
    METHOD(16, SetVelocity);
    METHOD(17, CommitDeferredSettings);
#undef METHOD
    return 18 * sizeof(x86::reg32);
}

}}
