#include <winapi/dinput/idirectinputdevice.h>
#include <winapi/support.h>
#include <winapi/wrapper.h>
#include <lib/memmap.h>
#include <platform/log.h>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace win32 { namespace dinput
{

x86::reg32 IDirectInputDevice::s_vtable = 0;

static const HRESULT DI_OK = 0, DIERR_UNSUPPORTED = 0x80004001, DIERR_OBJECTNOTFOUND = 0x80070002, DIERR_INVALIDPARAM = 0x80070057;

DEFINE_GUID(IID_IDirectInputDevice2A, 0x5944E682,0xC92E,0x11CF,0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00);

// DIDEVICEOBJECTINSTANCEA.
struct ObjectInstance
{
    DWORD   size;
    GUID    type;
    DWORD   offset, kind, flags;
    CHAR    name[MAX_PATH];
    DWORD   rest[8];            // force feedback and HID: 0x140 bytes in all
};

// DIPROPRANGE and DIPROPDWORD.
struct IDirectInputDevice::Property { DWORD size, headerSize, object, how; LONG value[2]; };

struct ObjectFormat { Packed<GUID> guid; DWORD offset, type, flags; };
struct IDirectInputDevice::DataFormat { DWORD size, objectSize, flags, dataSize, count; Packed<ObjectFormat> objects; };

// Where each object of a device goes in the state the game reads.
struct Layout
{
    struct Entry { const Input::Object* object; DWORD offset; };
    std::vector<Entry>  entries;
    DWORD               size = 0;
};
static std::map<const Input*, Layout> s_layouts;

static const x86::reg32 AnyInstance = 0xffff;

static GUID objectGuid(x86::reg32 data1)
{
    return GUID{ data1, x86::reg16(data1 == 0x55728220 ? 0xD33C : 0xC9F3), 0x11CF, { 0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00 } };
}

// Offset of an object in its device's standard format (c_dfDIKeyboard, c_dfDIMouse, c_dfDIJoystick).
static DWORD standardOffset(Input::Kind kind, x86::reg32 type)
{
    const DWORD instance = type >> 8 & 0xffff;
    if (type & 3)
        return 4 * instance;
    return instance + (kind == Input::Keyboard ? 0 : kind == Input::Mouse ? 12 : 48);
}

void DIDEVICEINSTANCE::fill(Input::Kind kind)
{
    static const GUID keyboard = { 0x6F1D2B61, 0xD5A0, 0x11CF, { 0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00 } };
    static const GUID mouse = { 0x6F1D2B60, 0xD5A0, 0x11CF, { 0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00 } };
    static const GUID joystick = { 0x4251809A, 0x67BE, 0x0000, { 'V','I','T','A','P','A','D',0 } };
    const DWORD size = dwSize;
    memset(this, 0, size < sizeof(*this) ? size_t(size) : sizeof(*this));
    dwSize = size;
    guidInstance = guidProduct = kind == Input::Keyboard ? keyboard : kind == Input::Mouse ? mouse : joystick;
    // With the subtype: enhanced keyboard, traditional mouse, game pad.
    dwDevType = kind == Input::Keyboard ? 0x403 : kind == Input::Mouse ? 0x202 : 0x404;
    snprintf(tszInstanceName, sizeof(tszInstanceName), "%s", Input(kind).name());
    snprintf(tszProductName, sizeof(tszProductName), "%s", Input(kind).name());
}

IDirectInputDevice::IDirectInputDevice(Input* input)
    :   IUnknown(IID_IDirectInputDevice2A)
{
    m_vtable = s_vtable;
    m_resource = input;
}

Input* IDirectInputDevice::input() const
{
    return static_cast<Input*>(m_resource);
}

#define UNUSED RC_USE(app); RC_USE(cpu)

HRESULT IDirectInputDevice::GetCapabilities(WinApplication* app, x86::CPU& cpu, DWORD* caps)
{
    UNUSED;
    if (!caps || caps[0] < 24)
        return DIERR_INVALIDPARAM;
    memset(caps + 1, 0, caps[0] - 4);
    DIDEVICEINSTANCE info;
    info.dwSize = sizeof(info);
    info.fill(input()->kind());
    caps[1] = 1;                // attached
    caps[2] = info.dwDevType;
    for (const Input::Object& object : input()->objects())
        ++caps[object.type & 3 ? 3 : 4];
    return DI_OK;
}

HRESULT IDirectInputDevice::EnumObjects(WinApplication* app, x86::CPU& cpu, x86::reg32 callback, x86::reg32 reference, DWORD flags)
{
    MemMap memory(sizeof(ObjectInstance));
    const x86::reg32 instance = memory.getBlockStart();
    for (const Input::Object& object : input()->objects())
    {
        if (flags & 0xff && !(object.type & flags & 0xff))
            continue;
        ObjectInstance* info = &app->getMemory<ObjectInstance>(instance);
        memset(info, 0, sizeof(*info));
        info->size = sizeof(*info);
        info->type = objectGuid(object.guid);
        info->offset = standardOffset(input()->kind(), object.type);
        info->kind = object.type;
        snprintf(info->name, sizeof(info->name), "%s", object.name);
        cpu.esp -= 12;
        app->getMemory<x86::reg32>(cpu.esp + 0) = callback;     // stands for the return address
        app->getMemory<x86::reg32>(cpu.esp + 4) = instance;
        app->getMemory<x86::reg32>(cpu.esp + 8) = reference;
        app->dynamic_call(callback, cpu);
        if (!cpu.eax)
            break;
    }
    return DI_OK;
}

// Range (4), dead zone (5) and saturation (6) of the joystick's axes; the game addresses them by offset.
HRESULT IDirectInputDevice::GetProperty(WinApplication* app, x86::CPU& cpu, x86::reg32 property, Property* p)
{
    UNUSED;
    if (input()->kind() != Input::Joystick || property < 4 || property > 6)
        return DIERR_UNSUPPORTED;
    if (p->how != 0 && p->object / 4 > 1)
        return DIERR_OBJECTNOTFOUND;
    const Input::Axis& axis = input()->axis(p->how ? p->object / 4 : 0);
    p->value[0] = property == 4 ? axis.minimum : property == 5 ? LONG(axis.deadZone) : LONG(axis.saturation);
    if (property == 4)
        p->value[1] = axis.maximum;
    return DI_OK;
}

HRESULT IDirectInputDevice::SetProperty(WinApplication* app, x86::CPU& cpu, x86::reg32 property, const Property* p)
{
    UNUSED;
    if (input()->kind() != Input::Joystick || property < 4 || property > 6)
        return DI_OK;
    for (x86::reg32 i = 0; i < 2; ++i)
    {
        if (p->how != 0 && p->object / 4 != i)
            continue;
        Input::Axis& axis = input()->axis(i);
        if (property == 4)
        {
            axis.minimum = p->value[0];
            axis.maximum = p->value[1];
        }
        else
            (property == 5 ? axis.deadZone : axis.saturation) = x86::reg32(p->value[0]);
    }
    return DI_OK;
}

HRESULT IDirectInputDevice::Acquire(WinApplication* app, x86::CPU& cpu)
{
    UNUSED;
    return DI_OK;
}

HRESULT IDirectInputDevice::GetDeviceState(WinApplication* app, x86::CPU& cpu, DWORD size, BYTE* data)
{
    UNUSED;
    const Layout& layout = s_layouts[input()];
    if (!data || size < layout.size)
        return DIERR_INVALIDPARAM;
    memset(data, 0, size);
    input()->poll();
    for (const Layout::Entry& entry : layout.entries)
    {
        const x86::sreg32 value = input()->value(*entry.object);
        if (entry.object->type & 3)
            memcpy(data + entry.offset, &value, 4);
        else
            data[entry.offset] = value ? 0x80 : 0;
    }
    return DI_OK;
}

HRESULT IDirectInputDevice::GetDeviceData(WinApplication* app, x86::CPU& cpu, DWORD, x86::reg32, DWORD* count, DWORD)
{
    UNUSED;
    if (count)
        *count = 0;
    return DI_OK;
}

// Each entry of a format takes the first object left that has its type, instance (or any) and GUID (or none).
HRESULT IDirectInputDevice::SetDataFormat(WinApplication* app, x86::CPU& cpu, const DataFormat* format)
{
    UNUSED;
    if (!format || format->size != sizeof(DataFormat) || format->objectSize != sizeof(ObjectFormat))
        return DIERR_INVALIDPARAM;
    Layout layout;
    layout.size = format->dataSize;
    const std::vector<Input::Object>& objects = input()->objects();
    std::vector<bool> used(objects.size());
    const ObjectFormat* wanted = format->count ? &app->getMemory<ObjectFormat>(format->objects) : nullptr;
    for (DWORD i = 0; i < format->count; ++i)
    {
        const ObjectFormat& w = wanted[i];
        const x86::reg32 instance = w.type >> 8 & 0xffff;
        bool found = false;
        for (size_t k = 0; k < objects.size() && !found; ++k)
        {
            const Input::Object& object = objects[k];
            if (used[k] || !(object.type & w.type & 0xff) || (instance != AnyInstance && instance != (object.type >> 8 & 0xffff)))
                continue;
            if (w.guid && app->getMemory<x86::reg32>(w.guid) != object.guid)
                continue;
            used[k] = found = true;
            layout.entries.push_back(Layout::Entry{ &object, w.offset });
        }
        if (!found && !(w.type & 0x80000000))       // DIDFT_OPTIONAL
        {
            pf::logInfo("dinput: %s has no object of type 0x%x", input()->name(), unsigned(w.type));
            return DIERR_INVALIDPARAM;
        }
    }
    s_layouts[input()] = layout;
    return DI_OK;
}

HRESULT IDirectInputDevice::SetEventNotification(WinApplication* app, x86::CPU& cpu, HANDLE)
{
    UNUSED;
    return DI_OK;
}

HRESULT IDirectInputDevice::SetCooperativeLevel(WinApplication* app, x86::CPU& cpu, HWND, DWORD)
{
    UNUSED;
    return DI_OK;
}

HRESULT IDirectInputDevice::GetDeviceInfo(WinApplication* app, x86::CPU& cpu, DIDEVICEINSTANCE* info)
{
    UNUSED;
    if (!info || info->dwSize < offsetof(DIDEVICEINSTANCE, guidFFDriver))
        return DIERR_INVALIDPARAM;
    info->fill(input()->kind());
    return DI_OK;
}

HRESULT IDirectInputDevice::Poll(WinApplication* app, x86::CPU& cpu)
{
    UNUSED;
    Input::update();
    return DI_OK;
}

HRESULT IDirectInputDevice::Unsupported(WinApplication* app, x86::CPU& cpu)
{
    unsupported(app, cpu, "IDirectInputDevice2", "a method for force feedback or the control panel");
}

x86::reg32 IDirectInputDevice::init(WinApplication* app, x86::reg32 memblockIndex, x86::reg8* memBlock)
{
    x86::reg32* vtable = reinterpret_cast<x86::reg32*>(memBlock);
    s_vtable = memblockIndex;
    vtable[0] = 0x400000;       // IUnknown_QueryInterface
    vtable[1] = 0x400001;       // IUnknown_AddRef
    vtable[2] = 0x400002;       // IUnknown_Release
    app->registerMethod(0x40005f, {"IDirectInputDevice2::(unsupported)",
                        &Wrapper<decltype(&IDirectInputDevice::Unsupported), &IDirectInputDevice::Unsupported>::stdcall});
    for (int i = 3; i < 27; ++i)
        vtable[i] = 0x40005f;
#define METHOD(slot, name)                                                                                              \
    app->registerMethod(0x400045 + slot, {"IDirectInputDevice2::" #name,                                                \
                        &Wrapper<decltype(&IDirectInputDevice::name), &IDirectInputDevice::name>::stdcall});            \
    vtable[slot] = 0x400045 + slot
    METHOD(3, GetCapabilities);
    METHOD(4, EnumObjects);
    METHOD(5, GetProperty);
    METHOD(6, SetProperty);
    METHOD(7, Acquire);
    METHOD(9, GetDeviceState);
    METHOD(10, GetDeviceData);
    METHOD(11, SetDataFormat);
    METHOD(12, SetEventNotification);
    METHOD(13, SetCooperativeLevel);
    METHOD(15, GetDeviceInfo);
    METHOD(25, Poll);
#undef METHOD
    vtable[8] = vtable[7];      // Unacquire, like Acquire, does nothing
    return 27 * sizeof(x86::reg32);
}

}}
