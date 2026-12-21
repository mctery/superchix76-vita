#ifndef WINAPI_EXTRA_H_
#define WINAPI_EXTRA_H_
// Windows functions SuperChix '76 needs beyond the UG1VITA runtime (src/port/winapi_extra.cpp, wave.cpp).
#include <x86.h>
#include <string>
#include <vector>
#include <winapi/types.h>
#include <winapi/ws2_32.h>

#define SC_ARGS WinApplication* app, x86::CPU& cpu
namespace win32
{
class WinApplication;
typedef x86::reg32 GuestPtr;

namespace ole32
{
HRESULT CoInitialize(SC_ARGS, GuestPtr);
void CoUninitialize(SC_ARGS);
HRESULT CoCreateInstance(SC_ARGS, const GUID* clsid, GuestPtr outer, DWORD context, const GUID* iid, LPDWORD result);
}
namespace imm32 { HANDLE ImmAssociateContext(SC_ARGS, HWND, HANDLE); }
namespace version
{
DWORD GetFileVersionInfoSizeA(SC_ARGS, LPCSTR file, LPDWORD handle);
BOOL GetFileVersionInfoA(SC_ARGS, LPCSTR file, DWORD handle, DWORD size, BYTE* data);
BOOL VerQueryValueA(SC_ARGS, GuestPtr block, LPCSTR name, LPDWORD value, LPDWORD size);
}
namespace winmm
{
struct MMIOINFO
{
    DWORD dwFlags, fccIOProc, pIOProc; UINT wErrorRet; DWORD htask; LONG cchBuffer;
    GuestPtr pchBuffer, pchNext, pchEndRead, pchEndWrite; LONG lBufOffset, lDiskOffset;
    DWORD adwInfo[3], dwReserved1, dwReserved2, hmmio;
};
struct MMCKINFO { DWORD ckid, cksize, fccType, dwDataOffset, dwFlags; };
HANDLE mmioOpenA(SC_ARGS, LPCSTR name, MMIOINFO* info, DWORD flags);
DWORD mmioClose(SC_ARGS, HANDLE, UINT);
LONG mmioRead(SC_ARGS, HANDLE, GuestPtr to, LONG count);
LONG mmioSeek(SC_ARGS, HANDLE, LONG offset, int origin);
DWORD mmioGetInfo(SC_ARGS, HANDLE, MMIOINFO*, UINT);
DWORD mmioSetInfo(SC_ARGS, HANDLE, const MMIOINFO*, UINT);
DWORD mmioAdvance(SC_ARGS, HANDLE, MMIOINFO*, UINT);
DWORD mmioDescend(SC_ARGS, HANDLE, MMCKINFO*, const MMCKINFO* parent, UINT flags);
DWORD mmioAscend(SC_ARGS, HANDLE, MMCKINFO*, UINT);
UINT mixerGetNumDevs(SC_ARGS);
DWORD mixerOpen(SC_ARGS, LPDWORD, UINT, DWORD, DWORD, DWORD);
DWORD mixerClose(SC_ARGS, HANDLE);
DWORD mixerGetLineInfoA(SC_ARGS, HANDLE, GuestPtr, DWORD);
DWORD mixerGetDevCapsA(SC_ARGS, UINT, GuestPtr, UINT);
DWORD mixerGetLineControlsA(SC_ARGS, HANDLE, GuestPtr, DWORD);
DWORD mixerSetControlDetails(SC_ARGS, HANDLE, GuestPtr, DWORD);
DWORD mixerGetControlDetailsA(SC_ARGS, HANDLE, GuestPtr, DWORD);
DWORD mciSendCommandA(SC_ARGS, DWORD device, UINT message, DWORD flags, GuestPtr parameters);
DWORD mciSendStringA(SC_ARGS, LPCSTR command, LPSTR result, UINT size, HWND callback);
BOOL mciGetErrorStringA(SC_ARGS, DWORD error, LPSTR text, UINT size);
}
namespace msacm32
{
struct ACMSTREAMHEADER
{
    DWORD cbStruct, fdwStatus, dwUser; GuestPtr pbSrc; DWORD cbSrcLength, cbSrcLengthUsed, dwSrcUser;
    GuestPtr pbDst; DWORD cbDstLength, cbDstLengthUsed, dwDstUser, dwReservedDriver[10];
};
DWORD acmMetrics(SC_ARGS, HANDLE, UINT metric, LPDWORD value);
DWORD acmStreamOpen(SC_ARGS, LPDWORD stream, HANDLE driver, const BYTE* source, const BYTE* target, GuestPtr filter,
                    DWORD callback, DWORD instance, DWORD flags);
DWORD acmStreamClose(SC_ARGS, HANDLE, DWORD);
DWORD acmStreamSize(SC_ARGS, HANDLE, DWORD input, LPDWORD output, DWORD flags);
DWORD acmStreamPrepareHeader(SC_ARGS, HANDLE, ACMSTREAMHEADER*, DWORD);
DWORD acmStreamUnprepareHeader(SC_ARGS, HANDLE, ACMSTREAMHEADER*, DWORD);
DWORD acmStreamConvert(SC_ARGS, HANDLE, ACMSTREAMHEADER*, DWORD);
}
namespace kernel32
{
BOOL WritePrivateProfileStringA(SC_ARGS, LPCSTR section, LPCSTR key, LPCSTR value, LPCSTR file);
UINT GetSystemDirectoryA(SC_ARGS, LPSTR buffer, UINT size);
HANDLE OpenEventA(SC_ARGS, DWORD, BOOL, LPCSTR);
HANDLE OpenMutexA(SC_ARGS, DWORD, BOOL, LPCSTR);
GuestPtr GlobalHandle(SC_ARGS, GuestPtr);
SIZE_T GlobalSize(SC_ARGS, GuestPtr);
// _lopen, _lclose, _lcreat, _lwrite and _llseek: the recompiler drops the underscore of import names.
int lopen(SC_ARGS, LPCSTR name, int mode);
int lclose(SC_ARGS, int file);
int lcreat(SC_ARGS, LPCSTR name, int attributes);
UINT lwrite(SC_ARGS, int file, LPCVOID data, UINT size);
LONG llseek(SC_ARGS, int file, LONG offset, int origin);
GuestPtr GlobalReAlloc(SC_ARGS, GuestPtr, SIZE_T, UINT);
BOOL FileTimeToSystemTime(SC_ARGS, const FILETIME*, SYSTEMTIME*);
BOOL FileTimeToLocalFileTime(SC_ARGS, const FILETIME*, FILETIME*);
BOOL GetComputerNameA(SC_ARGS, LPSTR buffer, LPDWORD size);
BOOL CreateProcessA(SC_ARGS, LPCSTR, LPSTR, GuestPtr, GuestPtr, BOOL, DWORD, GuestPtr, LPCSTR, GuestPtr, GuestPtr);
BOOL GetExitCodeProcess(SC_ARGS, HANDLE, LPDWORD);
}
namespace user32
{
BOOL MoveWindow(SC_ARGS, HWND, int x, int y, int width, int height, BOOL repaint);
HWND GetFocus(SC_ARGS);
BOOL SetWindowTextA(SC_ARGS, HWND, LPCSTR);
BOOL InvalidateRect(SC_ARGS, HWND, const RECT*, BOOL);
BOOL ValidateRect(SC_ARGS, HWND, const RECT*);
int GetClassNameA(SC_ARGS, HWND, LPSTR, int);
int GetWindowTextA(SC_ARGS, HWND, LPSTR, int);
}
namespace gdi32
{
DWORD SetTextColor(SC_ARGS, HDC, DWORD);
UINT SetTextAlign(SC_ARGS, HDC, UINT);
int SetBkMode(SC_ARGS, HDC, int);
int StretchDIBits(SC_ARGS, HDC, int, int, int, int, int, int, int, int, GuestPtr bits, GuestPtr info, UINT usage, DWORD operation);
}
namespace ws2_32 { GuestPtr inet_ntoa(SC_ARGS, DWORD); }
namespace wsock32 = ws2_32;
namespace advapi32
{
LSTATUS RegDeleteValueA(SC_ARGS, x86::reg32 key, LPCSTR name);
LSTATUS RegDeleteKeyA(SC_ARGS, x86::reg32 key, LPCSTR name);
LSTATUS RegEnumKeyExA(SC_ARGS, x86::reg32 key, DWORD index, LPSTR name, LPDWORD size, GuestPtr, LPSTR, GuestPtr, FILETIME*);
BOOL GetUserNameA(SC_ARGS, LPSTR name, LPDWORD size);
}
namespace shell32 { HINSTANCE FindExecutableA(SC_ARGS, LPCSTR file, LPCSTR directory, LPSTR result); }

// The disc in drive D: the user's own CD image (data track as ISO 9660). Absent: the drive does not exist.
namespace disc
{
// Sectors of the image file, 75 per second of music.
struct Track { bool audio; uint32_t start, length; };
// The image in a folder: the first .cue with its .bin, or disc.iso (no music).
bool insert(const char* folder, const char* cacheDirectory);
bool present();
const std::vector<Track>& tracks();
const std::string& imagePath();
const char* label();
x86::reg32 serial();
x86::reg32 sectors();       // size of the file system, in sectors of 2048 bytes
// Host file with the contents of a path on the disc (copied out of the image at its first use), empty if missing.
std::string hostFile(const std::string& path);
// The whole file at a path on the disc. False: not there, or the image cannot be read.
bool readFile(const std::string& path, std::vector<uint8_t>& data);
}
}
#undef SC_ARGS
#endif
