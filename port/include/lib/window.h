#ifndef LIB_WINDOW_H_
#define LIB_WINDOW_H_

#include <lib/winapp.h>
#include <winapi/types.h>
#include <string>
#include <vector>

namespace win32
{

struct WindowClass
{
    std::string name;
    ATOM        atom;
    x86::reg32  style;
    x86::reg32  wndProc;
    x86::reg32  windowExtra;
};

class Window : public GenericResource
{
public:
    Window(const WindowClass& windowClass, const char* title, x86::reg32 style, x86::reg32 exStyle,
           const RECT& rect);
    ~Window();

    x86::reg32 wndProc() const { return m_wndProc; }
    const RECT& rect() const { return m_rect; }
    LONG clientWidth() const { return m_clientWidth; }
    LONG clientHeight() const { return m_clientHeight; }
    void setRect(const RECT& rect);
    bool getLong(int index, x86::reg32* value) const;
    bool setLong(int index, x86::reg32 value, x86::reg32* previous);
    bool visible() const { return (m_style & StyleVisible) != 0; }
    void setVisible(bool visible);

    static RECT frameInsets(x86::reg32 style, x86::reg32 exStyle, bool menu);

    static ATOM registerClass(const WindowClass& windowClass);
    static bool unregisterClass(x86::reg32 nameOrAtom, const char* name);
    static const WindowClass* findClass(x86::reg32 nameOrAtom, const char* name);

    static x86::reg32 getMessage(const x86::CPU& cpu, MSG* result);
    static bool peekMessage(MSG* result, bool remove);
    static x86::reg32 postMessage(x86::reg32 hWnd, x86::reg32 message, x86::reg32 wParam, x86::reg32 lParam);
    static x86::reg32 focus();
    static x86::reg32 setFocus(x86::reg32 hWnd);

    static void pushKey(x86::reg32 virtualKey, x86::reg8 scancode, bool extended, bool down);
    static void pushChar(x86::reg32 charCode);
    static bool inputPending();
    static void postQuit();
    static void wake();

    static const x86::reg32 StyleVisible = 0x10000000;

private:
    void updateClient();

    x86::reg32              m_wndProc;
    x86::reg32              m_style;
    x86::reg32              m_exStyle;
    x86::reg32              m_userData;
    RECT                    m_rect;
    LONG                    m_clientWidth;
    LONG                    m_clientHeight;
    std::vector<x86::reg8>  m_extra;
};

}

#endif
