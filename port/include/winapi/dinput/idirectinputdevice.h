#ifndef DINPUT_IDIRECTINPUTDEVICE_H_
#define DINPUT_IDIRECTINPUTDEVICE_H_

#include <winapi/com.h>
#include <lib/input.h>

namespace win32 { namespace dinput
{

// The first words of DIDEVICEINSTANCEA, up to what DirectX 3 had.
struct DIDEVICEINSTANCE
{
    DWORD dwSize;
    GUID guidInstance;
    GUID guidProduct;
    DWORD dwDevType;
    CHAR tszInstanceName[MAX_PATH];
    CHAR tszProductName[MAX_PATH];
    GUID guidFFDriver;
    WORD wUsagePage;
    WORD wUsage;

    void fill(Input::Kind kind);        // dwSize stays
};

// One device (lib/input.h) with the state layout the game asks for. No force feedback and no buffered data.
class IDirectInputDevice : public com::IUnknown
{
public:
    explicit IDirectInputDevice(Input* input);

    static x86::reg32 init(WinApplication* app, x86::reg32 memblockIndex, x86::reg8* memBlock);

private:
    struct Property;
    struct DataFormat;
    Input* input() const;
    HRESULT GetCapabilities(WinApplication* app, x86::CPU& cpu, DWORD* caps);
    HRESULT EnumObjects(WinApplication* app, x86::CPU& cpu, x86::reg32 callback, x86::reg32 reference, DWORD flags);
    HRESULT GetProperty(WinApplication* app, x86::CPU& cpu, x86::reg32 property, Property* value);
    HRESULT SetProperty(WinApplication* app, x86::CPU& cpu, x86::reg32 property, const Property* value);
    HRESULT Acquire(WinApplication* app, x86::CPU& cpu);
    HRESULT GetDeviceState(WinApplication* app, x86::CPU& cpu, DWORD size, BYTE* data);
    HRESULT GetDeviceData(WinApplication* app, x86::CPU& cpu, DWORD size, x86::reg32 data, DWORD* count, DWORD flags);
    HRESULT SetDataFormat(WinApplication* app, x86::CPU& cpu, const DataFormat* format);
    HRESULT SetEventNotification(WinApplication* app, x86::CPU& cpu, HANDLE event);
    HRESULT SetCooperativeLevel(WinApplication* app, x86::CPU& cpu, HWND window, DWORD flags);
    HRESULT GetDeviceInfo(WinApplication* app, x86::CPU& cpu, DIDEVICEINSTANCE* info);
    HRESULT Poll(WinApplication* app, x86::CPU& cpu);
    HRESULT Unsupported(WinApplication* app, x86::CPU& cpu);

    static x86::reg32 s_vtable;
};

}}

#endif
