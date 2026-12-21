// Windows functions SuperChix '76 needs beyond the UG1VITA runtime. There is no shell, network, mixer or second
// process on the Vita: those calls report that, as Windows does when the service is missing.
#include "preload.h"
#include <winapi/extra.h>
#include <winapi/kernel32.h>
#include <winapi/support.h>
#include <lib/event.h>
#include <lib/file.h>
#include <lib/heap.h>
#include <lib/registry.h>
#include <lib/window.h>
#include <platform/log.h>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <strings.h>
#include <vector>

#define SC_ARGS WinApplication* app, x86::CPU& cpu
#define SC_UNUSED RC_USE(app); RC_USE(cpu)

namespace win32
{

static bool copyText(char* buffer, DWORD size, const char* text)
{
    if (!buffer || strlen(text) >= size)
        return false;
    strcpy(buffer, text);
    return true;
}

namespace ole32
{
HRESULT CoInitialize(SC_ARGS, GuestPtr) { SC_UNUSED; return 0; }
void CoUninitialize(SC_ARGS) { SC_UNUSED; }
HRESULT CoCreateInstance(SC_ARGS, const GUID* clsid, GuestPtr, DWORD, const GUID*, LPDWORD result)
{
    pf::logInfo("CoCreateInstance: class %08x is not registered (from 0x%08x)", unsigned(clsid->Data1), callerAddress(app, cpu));
    if (result)
        *result = 0;
    return 0x80040154;  // REGDB_E_CLASSNOTREG
}
}

namespace imm32 { HANDLE ImmAssociateContext(SC_ARGS, HWND, HANDLE) { SC_UNUSED; return 0; } }

// Versions of the system libraries the runtime stands in for: the DirectX 7.0 ones (4.07.00.0700). The game reads them
// from its system folder (main.cpp puts empty files of these names there).
namespace version
{
static const DWORD InfoSize = 52;

static bool provided(LPCSTR file)
{
    const char* name = strrchr(file, '\\');
    name = name ? name + 1 : file;
    for (const char* known : { "ddraw.dll", "d3dim.dll", "dsound.dll", "dinput.dll" })
    {
        if (strcasecmp(name, known) == 0)
            return true;
    }
    return false;
}

DWORD GetFileVersionInfoSizeA(SC_ARGS, LPCSTR file, LPDWORD handle)
{
    if (handle)
        *handle = 0;
    if (provided(file))
        return InfoSize;
    pf::logInfo("GetFileVersionInfoSize: %s has no version (from 0x%08x)", file, callerAddress(app, cpu));
    return 0;
}

// The block is the VS_FIXEDFILEINFO itself.
BOOL GetFileVersionInfoA(SC_ARGS, LPCSTR file, DWORD, DWORD size, BYTE* data)
{
    SC_UNUSED;
    if (!provided(file) || size < InfoSize)
        return 0;
    const DWORD info[InfoSize / 4] = { 0xfeef04bd, 0x10000, 0x00040007, 700, 0x00040007, 700, 0x3f, 0, 4, 2, 0, 0, 0 };
    memcpy(data, info, InfoSize);
    return 1;
}

BOOL VerQueryValueA(SC_ARGS, GuestPtr block, LPCSTR name, LPDWORD value, LPDWORD size)
{
    RC_USE(cpu);
    if (strcmp(name, "\\") != 0 || x86::reg32(app->getMemory<x86::reg32>(block)) != 0xfeef04bd)
        return 0;
    *value = block;
    *size = InfoSize;
    return 1;
}
}

namespace winmm
{
const DWORD NoDriver = 6;
UINT mixerGetNumDevs(SC_ARGS) { SC_UNUSED; return 0; }
DWORD mixerOpen(SC_ARGS, LPDWORD, UINT, DWORD, DWORD, DWORD) { SC_UNUSED; return NoDriver; }
DWORD mixerClose(SC_ARGS, HANDLE) { SC_UNUSED; return NoDriver; }
DWORD mixerGetLineInfoA(SC_ARGS, HANDLE, GuestPtr, DWORD) { SC_UNUSED; return NoDriver; }
DWORD mixerGetDevCapsA(SC_ARGS, UINT, GuestPtr, UINT) { SC_UNUSED; return NoDriver; }
DWORD mixerGetLineControlsA(SC_ARGS, HANDLE, GuestPtr, DWORD) { SC_UNUSED; return NoDriver; }
DWORD mixerSetControlDetails(SC_ARGS, HANDLE, GuestPtr, DWORD) { SC_UNUSED; return NoDriver; }
DWORD mixerGetControlDetailsA(SC_ARGS, HANDLE, GuestPtr, DWORD) { SC_UNUSED; return NoDriver; }
}

namespace kernel32
{

// Rewrites an .ini file with one value changed; key null removes the section, value null the key.
BOOL WritePrivateProfileStringA(SC_ARGS, LPCSTR section, LPCSTR key, LPCSTR value, LPCSTR file)
{
    SC_UNUSED;
    if (!section || !file)
        return 1;       // flush of the profile cache: nothing is cached
    const std::string path = File::hostPath(file);
    std::vector<std::string> lines;
    if (FILE* in = fopen(File::readHost(path).c_str(), "rb"))         // or the installer's, the first time
    {
        char line[1024];
        while (fgets(line, sizeof(line), in))
        {
            std::string s(line);
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r'))
                s.pop_back();
            lines.push_back(s);
        }
        fclose(in);
    }
    const std::string header = std::string("[") + section + "]";
    size_t begin = 0;
    while (begin < lines.size() && strncasecmp(lines[begin].c_str(), header.c_str(), header.size()) != 0)
        ++begin;
    if (begin == lines.size())
    {
        if (!key || !value)
            return 1;
        lines.push_back(header);
    }
    size_t end = ++begin;
    while (end < lines.size() && lines[end][0] != '[')
        ++end;
    if (!key)
        lines.erase(lines.begin() + (begin - 1), lines.begin() + end);
    else
    {
        size_t at = begin;
        for (; at < end; ++at)
        {
            std::string name = lines[at].substr(0, lines[at].find('='));
            while (!name.empty() && (name.back() == ' ' || name.back() == '\t'))
                name.pop_back();
            if (strcasecmp(name.c_str(), key) == 0)
                break;
        }
        const std::string entry = value ? std::string(key) + "=" + value : std::string();
        if (at < end && value)
            lines[at] = entry;
        else if (at < end)
            lines.erase(lines.begin() + at);
        else if (value)
        {
            while (end > begin && lines[end - 1].empty())
                --end;
            lines.insert(lines.begin() + end, entry);
        }
    }
    port::preload::drop(path);
    FILE* out = fopen(path.c_str(), "wb");
    if (!out)
    {
        setLastError(app, cpu, error::AccessDenied);
        return 0;
    }
    for (const std::string& s : lines)
        fprintf(out, "%s\r\n", s.c_str());
    fclose(out);
    File::changed(path);
    return 1;
}

UINT GetSystemDirectoryA(SC_ARGS, LPSTR buffer, UINT size)
{
    SC_UNUSED;
    static const char path[] = "C:\\WINDOWS\\SYSTEM";
    return copyText(buffer, size, path) ? UINT(sizeof(path) - 1) : UINT(sizeof(path));
}
HANDLE OpenEventA(SC_ARGS, DWORD, BOOL, LPCSTR) { setLastError(app, cpu, error::FileNotFound); return 0; }
HANDLE OpenMutexA(SC_ARGS, DWORD, BOOL, LPCSTR) { setLastError(app, cpu, error::FileNotFound); return 0; }
GuestPtr GlobalHandle(SC_ARGS, GuestPtr memory) { SC_UNUSED; return memory; }
SIZE_T GlobalSize(SC_ARGS, GuestPtr memory)
{
    SC_UNUSED;
    const x86::reg32 size = heap::size(memory);
    return size == 0xffffffff ? 0 : size;
}

int lopen(SC_ARGS, LPCSTR name, int mode) { return _lopen(app, cpu, name, mode); }
int lclose(SC_ARGS, int file) { return _lclose(app, cpu, file); }
int lcreat(SC_ARGS, LPCSTR name, int)
{
    RC_USE(cpu);
    win32::File* file = new win32::File(name, GENERIC_READ | GENERIC_WRITE, 0, CREATE_ALWAYS);
    if (*file)
        return app->allocateResource(file);
    delete file;
    return -1;
}
UINT lwrite(SC_ARGS, int file, LPCVOID data, UINT size)
{
    DWORD written = 0;
    return WriteFile(app, cpu, HANDLE(file), data, size, &written, nullptr) ? UINT(written) : 0xffffffff;
}
LONG llseek(SC_ARGS, int file, LONG offset, int origin)
{
    return LONG(SetFilePointer(app, cpu, HANDLE(file), offset, nullptr, DWORD(origin)));
}

GuestPtr GlobalReAlloc(SC_ARGS, GuestPtr memory, SIZE_T bytes, UINT flags)
{
    SC_UNUSED;
    const x86::reg32 old = heap::size(memory);
    if (old == 0xffffffff)
        return 0;
    if (flags & 0x80)   // GMEM_MODIFY changes attributes only
        return memory;
    const GuestPtr to = heap::allocate(bytes, (flags & 0x40) != 0);
    if (!to)
        return 0;
    memcpy(g_guestBase + to, g_guestBase + memory, old < bytes ? old : bytes);
    heap::release(memory);
    return to;
}
BOOL FileTimeToSystemTime(SC_ARGS, const FILETIME* from, SYSTEMTIME* to)
{
    SC_UNUSED;
    const uint64_t ticks = uint64_t(from->dwHighDateTime) << 32 | from->dwLowDateTime;
    const time_t seconds = time_t(ticks / 10000000 - 11644473600ull);
    struct tm t;
    gmtime_r(&seconds, &t);
    to->wYear = WORD(t.tm_year + 1900);
    to->wMonth = WORD(t.tm_mon + 1);
    to->wDayOfWeek = WORD(t.tm_wday);
    to->wDay = WORD(t.tm_mday);
    to->wHour = WORD(t.tm_hour);
    to->wMinute = WORD(t.tm_min);
    to->wSecond = WORD(t.tm_sec);
    to->wMilliseconds = WORD(ticks / 10000 % 1000);
    return 1;
}
BOOL FileTimeToLocalFileTime(SC_ARGS, const FILETIME* from, FILETIME* to) { SC_UNUSED; *to = *from; return 1; }
BOOL GetComputerNameA(SC_ARGS, LPSTR buffer, LPDWORD size)
{
    SC_UNUSED;
    if (!copyText(buffer, *size, "VITA"))
        return 0;
    *size = 4;
    return 1;
}
BOOL CreateProcessA(SC_ARGS, LPCSTR program, LPSTR command, GuestPtr, GuestPtr, BOOL, DWORD, GuestPtr, LPCSTR, GuestPtr, GuestPtr)
{
    pf::logInfo("CreateProcess: %s %s is not available (from 0x%08x)", program ? program : "", command ? command : "",
                callerAddress(app, cpu));
    setLastError(app, cpu, error::FileNotFound);
    return 0;
}
BOOL GetExitCodeProcess(SC_ARGS, HANDLE, LPDWORD) { setLastError(app, cpu, error::InvalidHandle); return 0; }
}

namespace user32
{
BOOL MoveWindow(SC_ARGS, HWND hWnd, int x, int y, int width, int height, BOOL)
{
    RC_USE(cpu);
    Window* window = dynamic_cast<Window*>(app->getResource(hWnd));
    if (!window)
        return 0;
    RECT rect = { x, y, x + width, y + height };
    window->setRect(rect);
    return 1;
}
HWND GetFocus(SC_ARGS) { SC_UNUSED; return Window::focus(); }
BOOL SetWindowTextA(SC_ARGS, HWND, LPCSTR) { SC_UNUSED; return 1; }
BOOL InvalidateRect(SC_ARGS, HWND, const RECT*, BOOL) { SC_UNUSED; return 1; }
BOOL ValidateRect(SC_ARGS, HWND, const RECT*) { SC_UNUSED; return 1; }
int GetClassNameA(SC_ARGS, HWND, LPSTR text, int size) { SC_UNUSED; if (size > 0) text[0] = 0; return 0; }
int GetWindowTextA(SC_ARGS, HWND, LPSTR text, int size) { SC_UNUSED; if (size > 0) text[0] = 0; return 0; }
}

namespace gdi32
{
DWORD SetTextColor(SC_ARGS, HDC, DWORD) { SC_UNUSED; return 0; }
UINT SetTextAlign(SC_ARGS, HDC, UINT) { SC_UNUSED; return 0; }
int SetBkMode(SC_ARGS, HDC, int) { SC_UNUSED; return 1; }
// Only the software renderer's own window output uses it; its pictures here are read from memory.
int StretchDIBits(SC_ARGS, HDC, int, int, int, int, int, int, int, int, GuestPtr, GuestPtr, UINT, DWORD)
{
    SC_UNUSED;
    LOG_ONCE("StretchDIBits: not shown");
    return 0;
}
}

namespace ws2_32 { GuestPtr inet_ntoa(SC_ARGS, DWORD) { offline(app, cpu, "inet_ntoa"); return 0; } }

namespace advapi32
{
static registry::Key* keyOf(WinApplication* app, x86::reg32 handle)
{
    if (registry::Key* root = registry::root(handle))
        return root;
    RegistryKey* key = dynamic_cast<RegistryKey*>(app->getResource(handle));
    return key ? key->key() : nullptr;
}
LSTATUS RegDeleteValueA(SC_ARGS, x86::reg32 handle, LPCSTR name)
{
    RC_USE(cpu);
    registry::Key* key = keyOf(app, handle);
    return !key ? 6 : registry::removeValue(key, name ? name : "") ? 0 : 2;
}
LSTATUS RegDeleteKeyA(SC_ARGS, x86::reg32 handle, LPCSTR name)
{
    RC_USE(cpu);
    registry::Key* key = keyOf(app, handle);
    return !key ? 6 : registry::removeKey(key, name) ? 0 : 2;
}
LSTATUS RegEnumKeyExA(SC_ARGS, x86::reg32 handle, DWORD index, LPSTR name, LPDWORD size, GuestPtr, LPSTR, GuestPtr, FILETIME* time)
{
    RC_USE(cpu);
    registry::Key* key = keyOf(app, handle);
    std::string child;
    if (!key)
        return 6;
    if (!registry::childName(key, index, &child))
        return 259;     // ERROR_NO_MORE_ITEMS
    if (!copyText(name, *size, child.c_str()))
        return 234;     // ERROR_MORE_DATA
    *size = DWORD(child.size());
    if (time)
        *time = FILETIME();
    return 0;
}
BOOL GetUserNameA(SC_ARGS, LPSTR name, LPDWORD size)
{
    SC_UNUSED;
    if (!copyText(name, *size, "Player"))
        return 0;
    *size = 7;
    return 1;
}
}

namespace shell32 { HINSTANCE FindExecutableA(SC_ARGS, LPCSTR, LPCSTR, LPSTR result) { SC_UNUSED; if (result) result[0] = 0; return 31; } }

}
