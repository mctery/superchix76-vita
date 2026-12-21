#ifndef shfolder_H_
#define shfolder_H_

#include <x86.h>
#include <winapi/types.h>

namespace win32 { class WinApplication; }

namespace win32 { namespace shfolder
{

HRESULT SHGetFolderPathA(WinApplication* app, x86::CPU& cpu, HWND hwndOwner, int nFolder, HANDLE hToken,
                         DWORD dwFlags, LPSTR pszPath);

extern const char* const SaveRoot;

}}

#endif
