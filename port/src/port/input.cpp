// Controls of SuperChix '76. The game knows a keyboard, a mouse and a joystick; the layout follows what it is doing:
//
//   Menus   D-pad or left stick: arrow keys, which move the pointer from button to button. Cross: Enter (press it).
//           Circle: Escape. Start: "Next" or "Race". Touch screen: pointer and click. (The pointer is not drawn: mainloop.cpp.)
//   Race    Left stick: joystick X and Y. Cross or R: accelerate. Square or L: brake, reverse. Circle: hand brake.
//           Triangle: camera (F2). Select: horn (H). Start: Escape (pause menu). D-pad left, right: steer.
//   Films   (logos, demo, replay, finish, credits) Cross, Circle or Start: Escape.
//
// The game listens to the keyboard or to the joystick, as its Controls option says (the menu or the J key), so each
// action is sent as both. The joystick's buttons are the ones of controls.ini: 1 brake, 2 accelerate, 3 hand brake.
//
// input_script=<file> in sc76.cfg plays a file of the data folder instead of the pad, one command per line:
//   wait <ms> | state <hex> [timeout ms] | press <button> [ms] | hold <button> | release <button> | stick <x> <y> |
//   rstick <x> <y> | touch <x> <y> | untouch | drive on|fast|off | level <n> | shot <name> | dump | log <text> | end
// "drive" and "level" are for tests only: the car follows the road by itself; the first race uses the track of race <n> of
// the championship (0 to 8, in the menu).
#include "did3d.h"
#include "record.h"

#include <lib/guest.h>
#include <lib/input.h>
#include <lib/timer.h>
#include <platform/config.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace port { bool onOptionsPage(); }     // mainloop.cpp

namespace win32
{

bool autopilot(uint32_t now, bool fast, float& steer, float& gas);     // autopilot.cpp

namespace
{

// ---- The game ----

const x86::reg32 RaceCount = 0x4da34c, Races = 0x4da350, RaceSize = 0x28;      // the championship: track, direction, mode
const x86::reg32 GameState = 0x4db274, PointerX = 0x4e3eec, PointerY = 0x4e3ef0, MenuWidth = 0x4e3efc, MenuHeight = 0x4e3ee8;

x86::sreg32 guestInt(x86::reg32 address) { x86::sreg32 v; memcpy(&v, g_guestBase + address, 4); return v; }

enum Layout { Menu, Race, Film, Wait };

Layout layoutOf(x86::sreg32 state)
{
    switch (state)
    {
    case 0x5: case 0x6: case 0x15: case 0x16:
        return Menu;                                        // menu, course selection, pause, pause menu
    case 0xd: case 0xe: case 0xf: case 0x10:
        return Race;                                        // traffic lights, race
    case 0x2: case 0x3: case 0x4: case 0xc: case 0x11: case 0x12: case 0x13: case 0x19:
        return Film;                                        // logos, credits, demo, replay, finish
    default:
        return Wait;                                        // loading
    }
}

// ---- Keys ----

enum Dik : x86::reg8
{
    Escape = 0x01, Enter = 0x1c, KeyH = 0x23, KeyF2 = 0x3c, Numpad8 = 0x48, Numpad2 = 0x50, Numpad0 = 0x52,
    UpArrow = 0xc8, LeftArrow = 0xcb, RightArrow = 0xcd, DownArrow = 0xd0
};

// DirectInput's key names by code (DIK_*).
struct KeyName { x86::reg8 code; const char* name; };
const KeyName s_keyNames[] =
{
    { 0x01, "Escape" }, { 0x02, "1" }, { 0x03, "2" }, { 0x04, "3" }, { 0x05, "4" }, { 0x06, "5" }, { 0x07, "6" }, { 0x08, "7" },
    { 0x09, "8" }, { 0x0a, "9" }, { 0x0b, "0" }, { 0x0c, "-" }, { 0x0d, "=" }, { 0x0e, "Backspace" }, { 0x0f, "Tab" },
    { 0x10, "Q" }, { 0x11, "W" }, { 0x12, "E" }, { 0x13, "R" }, { 0x14, "T" }, { 0x15, "Y" }, { 0x16, "U" }, { 0x17, "I" },
    { 0x18, "O" }, { 0x19, "P" }, { 0x1a, "[" }, { 0x1b, "]" }, { 0x1c, "Enter" }, { 0x1d, "Left Ctrl" }, { 0x1e, "A" },
    { 0x1f, "S" }, { 0x20, "D" }, { 0x21, "F" }, { 0x22, "G" }, { 0x23, "H" }, { 0x24, "J" }, { 0x25, "K" }, { 0x26, "L" },
    { 0x27, ";" }, { 0x28, "'" }, { 0x29, "`" }, { 0x2a, "Left Shift" }, { 0x2b, "\\" }, { 0x2c, "Z" }, { 0x2d, "X" },
    { 0x2e, "C" }, { 0x2f, "V" }, { 0x30, "B" }, { 0x31, "N" }, { 0x32, "M" }, { 0x33, "," }, { 0x34, "." }, { 0x35, "/" },
    { 0x36, "Right Shift" }, { 0x37, "Numpad *" }, { 0x38, "Left Alt" }, { 0x39, "Space" }, { 0x3a, "CapsLock" },
    { 0x3b, "F1" }, { 0x3c, "F2" }, { 0x3d, "F3" }, { 0x3e, "F4" }, { 0x3f, "F5" }, { 0x40, "F6" }, { 0x41, "F7" },
    { 0x42, "F8" }, { 0x43, "F9" }, { 0x44, "F10" }, { 0x45, "NumLock" }, { 0x46, "ScrollLock" }, { 0x47, "Numpad 7" },
    { 0x48, "Numpad 8" }, { 0x49, "Numpad 9" }, { 0x4a, "Numpad -" }, { 0x4b, "Numpad 4" }, { 0x4c, "Numpad 5" },
    { 0x4d, "Numpad 6" }, { 0x4e, "Numpad +" }, { 0x4f, "Numpad 1" }, { 0x50, "Numpad 2" }, { 0x51, "Numpad 3" },
    { 0x52, "Numpad 0" }, { 0x53, "Numpad ." }, { 0x57, "F11" }, { 0x58, "F12" }, { 0x9c, "Numpad Enter" },
    { 0x9d, "Right Ctrl" }, { 0xb5, "Numpad /" }, { 0xb7, "SysRq" }, { 0xb8, "Right Alt" }, { 0xc7, "Home" },
    { 0xc8, "Up Arrow" }, { 0xc9, "PgUp" }, { 0xcb, "Left Arrow" }, { 0xcd, "Right Arrow" }, { 0xcf, "End" },
    { 0xd0, "Down Arrow" }, { 0xd1, "PgDn" }, { 0xd2, "Insert" }, { 0xd3, "Delete" },
};
const char* const s_buttonNames[] = { "Button 0", "Button 1", "Button 2", "Button 3", "Button 4", "Button 5", "Button 6", "Button 7" };
const int MouseButtons = 3, JoystickButtons = 8;

// ---- Pad ----

enum Button { Cross, Circle, Square, Triangle, L, R, Select, Start, Up, Down, Left, Right, ButtonCount };
const struct { const char* name; unsigned mask; } s_buttons[ButtonCount] =
{
    { "cross", SCE_CTRL_CROSS }, { "circle", SCE_CTRL_CIRCLE }, { "square", SCE_CTRL_SQUARE }, { "triangle", SCE_CTRL_TRIANGLE },
    { "l", SCE_CTRL_LTRIGGER }, { "r", SCE_CTRL_RTRIGGER }, { "select", SCE_CTRL_SELECT }, { "start", SCE_CTRL_START },
    { "up", SCE_CTRL_UP }, { "down", SCE_CTRL_DOWN }, { "left", SCE_CTRL_LEFT }, { "right", SCE_CTRL_RIGHT },
};

struct Pad
{
    unsigned    buttons;        // bit per Button
    float       stick[4];       // left x, y, right x, y: -1 to 1, y down
    bool        touched;
    float       touch[2];       // 0 to 1 across the screen
};

// ---- Script ----

class Script
{
public:
    bool active();
    Pad step(uint32_t now);             // the pad as the script holds it

private:
    void advance(uint32_t now);

    std::vector<std::string>    m_lines;
    size_t                      m_line = 0;
    bool                        m_loaded = false, m_active = false;
    uint32_t                    m_until = 0, m_started = 0;     // the current line ends then, and began then
    int                         m_press = -1;                   // button of a press
    Pad                         m_pad = {};
    bool                        m_drive = false, m_fast = false;
    float                       m_steer = 0, m_gas = 0;
};

bool Script::active()
{
    if (m_loaded)
        return m_active;
    m_loaded = true;
    const char* name = pf::Config::getString("input_script", "");
    if (!*name)
        return false;
    FILE* file = fopen((std::string("ux0:data/SuperChix76/") + name).c_str(), "rb");
    if (!file)
        return false;
    char line[256];
    while (fgets(line, sizeof(line), file))
    {
        line[strcspn(line, "\r\n#")] = 0;
        if (line[strspn(line, " ")])
            m_lines.push_back(line + strspn(line, " "));
    }
    fclose(file);
    pf::logInfo("script: %s, %u lines", name, unsigned(m_lines.size()));
    return m_active = true;
}

Pad Script::step(uint32_t now)
{
    advance(now);
    Pad pad = m_pad;
    if (m_drive && guestInt(GameState) == 0xf && autopilot(now, m_fast, m_steer, m_gas))
    {
        pad.stick[0] = m_steer;
        pad.buttons |= m_gas > 0.0f ? 1u << Cross : m_gas < 0.0f ? 1u << Square : 0;
    }
    return pad;
}

void Script::advance(uint32_t now)
{
    while (m_active && int32_t(now - m_until) >= 0)
    {
        if (m_press >= 0)
        {
            m_pad.buttons &= ~(1u << m_press);      // release, then a pause so the game sees it
            m_press = -1;
            m_until = now + 150;
            continue;
        }
        if (m_line >= m_lines.size())
        {
            m_active = false;
            pf::logInfo("script: end");
            port::recordEnd();
            break;
        }
        char command[32] = "", word[160] = "";
        double a = 0.0, b = 0.0;
        const char* line = m_lines[m_line].c_str();
        sscanf(line, "%31s %159[^\n]", command, word);
        const int numbers = sscanf(word, "%lf %lf", &a, &b);
        int button = -1;
        for (int i = 0; i < ButtonCount; ++i)
        {
            const size_t length = strlen(s_buttons[i].name);
            if (strncmp(word, s_buttons[i].name, length) == 0 && (word[length] == 0 || word[length] == ' '))
                button = i;
        }
        if (!m_started)
            m_started = now;
        uint32_t duration = 0;
        if (!strcmp(command, "wait"))
            duration = uint32_t(a);
        else if (!strcmp(command, "state"))
        {
            unsigned state = 0, timeout = 60000;
            sscanf(word, "%x %u", &state, &timeout);
            if (guestInt(GameState) != int(state) && now - m_started < timeout)
            {
                m_until = now + 30;
                return;                             // the same line again
            }
            pf::logInfo("script: state %x %s after %u ms", unsigned(guestInt(GameState)),
                        guestInt(GameState) == int(state) ? "reached" : "instead (timeout)", unsigned(now - m_started));
        }
        else if (!strcmp(command, "press") && button >= 0)
        {
            unsigned ms = 120;
            sscanf(word, "%*s %u", &ms);
            m_pad.buttons |= 1u << button;
            m_press = button;
            duration = ms;
        }
        else if (!strcmp(command, "hold") && button >= 0)
            m_pad.buttons |= 1u << button;
        else if (!strcmp(command, "release") && button >= 0)
            m_pad.buttons &= ~(1u << button);
        else if ((!strcmp(command, "stick") || !strcmp(command, "rstick")) && numbers == 2)
        {
            const int at = command[0] == 'r' ? 2 : 0;
            m_pad.stick[at] = float(a);
            m_pad.stick[at + 1] = float(b);
        }
        else if (!strcmp(command, "touch") && numbers == 2)
        {
            m_pad.touched = true;
            m_pad.touch[0] = float(a);
            m_pad.touch[1] = float(b);
            duration = 300;
        }
        else if (!strcmp(command, "untouch"))
        {
            m_pad.touched = false;
            duration = 200;
        }
        else if (!strcmp(command, "level") && numbers >= 1)
        {
            if (int(a) > 0 && int(a) < guestInt(RaceCount))
                memcpy(g_guestBase + Races, g_guestBase + Races + RaceSize * int(a), RaceSize);
            pf::logInfo("script: the first race is on %.32s, %s", reinterpret_cast<const char*>(g_guestBase + Races),
                        guestInt(Races + 0x20) ? "backward" : "forward");
        }
        else if (!strcmp(command, "drive"))
        {
            m_fast = !strcmp(word, "fast");
            m_drive = m_fast || !strcmp(word, "on");
        }
        else if (!strcmp(command, "dump"))
            did3d::dumpFrame();                     // log every draw of the next picture
        else if (!strcmp(command, "shot"))
        {
            pf::logInfo("script: shot %s", word);   // the test runner takes the picture
            duration = 900;
        }
        else if (!strcmp(command, "log"))
            pf::logInfo("script: %s (state %x)", word, unsigned(guestInt(GameState)));
        else if (!strcmp(command, "end"))
            m_line = m_lines.size();
        else
            pf::logError("script: \"%s\" is not understood", line);
        ++m_line;
        m_started = 0;
        m_until = now + duration;
    }
}

// ---- State ----

pf::LwMutex s_mutex("input");
Script      s_script;
uint32_t    s_readMs = 0;
uint32_t    s_sampledUs = 0, s_frameUs = 0; // when the pad was read last, and for the game's current picture
Pad         s_pad = {};
Layout      s_layout = Wait;
unsigned    s_blocked = 0;                  // held since before the layout changed: ignored until released
bool        s_keys[256];
unsigned    s_joyButtons = 0;
float       s_axes[2] = { 0, 0 };           // joystick, -1 to 1
float       s_wheel = 0;                    // steering of the D-pad, moving towards its side
double      s_mouse[2] = { 0, 0 };
bool        s_tapped = false;               // a touch presses what the pointer is on
bool        s_buttonsUsed = true;           // the buttons were used last, not the touch screen

// A touch moves the pointer there, presses and releases. The game moves its pointer by the motion it reads, so each
// step waits until it has read the last one.
struct Tap
{
    enum { Idle, Move, Down, Held } phase = Idle;
    int     wait = 0, tries = 0;
    float   x = 0, y = 0;
    bool    click = true;
} s_tap;

Pad readPad()
{
    Pad pad = {};
    SceCtrlData data;
    memset(&data, 0, sizeof(data));
    data.lx = data.ly = data.rx = data.ry = 128;
    sceCtrlPeekBufferPositive(0, &data, 1);
    for (int i = 0; i < ButtonCount; ++i)
        pad.buttons |= data.buttons & s_buttons[i].mask ? 1u << i : 0;
    const unsigned char raw[4] = { data.lx, data.ly, data.rx, data.ry };
    for (int i = 0; i < 4; ++i)
        pad.stick[i] = std::max(-1.0f, std::min(1.0f, (float(raw[i]) - 127.5f) / 127.5f));
    static bool s_ready = false;
    if (!s_ready)
    {
        sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
        s_ready = true;
    }
    SceTouchData touch;
    if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) >= 0 && touch.reportNum > 0)
    {
        pad.touched = true;
        pad.touch[0] = float(touch.report[0].x) / 1920.0f;
        pad.touch[1] = float(touch.report[0].y) / 1088.0f;
    }
    return pad;
}

// Stick deflection to joystick position. The game ignores positions below 0.1 and steers fully from 0.6 on; the curve
// spreads that range over the stick's travel, finer around the centre.
float shape(float v)
{
    const float size = std::fabs(v), t = std::min(1.0f, (size - 0.1f) / 0.82f);
    if (t <= 0.0f)
        return 0.0f;
    return std::copysign(0.1f + 0.5f * (0.45f * t + 0.55f * t * t), v);
}

// On the Options page left and right change the line that is lit, as a pad's user expects (the game itself would go to the
// nearest button on that side). A switch is pressed; a line with two arrows gets a tap on the one of that side.
void changeOption(bool left, bool right)
{
    static bool s_held = false;
    const bool pressed = (left || right) && !s_held;
    s_held = left || right;
    const float width = float(guestInt(MenuWidth)), height = float(guestInt(MenuHeight));
    const float y = float(guestInt(PointerY)) / std::max(1.0f, height);
    if (y < 0.48f)
    {
        s_keys[Enter] |= s_held;
        return;
    }
    static const float s_arrows[3] = { 0.647f, 0.735f, 0.828f };        // Resolution, Detail, Controls
    if (pressed && s_tap.phase == Tap::Idle)
        for (float row : s_arrows)
            if (y > row - 0.07f && y < row + 0.03f)
            {
                s_tap = Tap();
                s_tap.phase = Tap::Move;
                s_tap.x = (right ? 0.605f : 0.415f) * width;
                s_tap.y = row * height;
                break;
            }
}

void readLocked()
{
    const uint32_t now = timeGetTickCount();
    if (now - s_readMs < 4 && s_readMs)
        return;
    const float dt = std::min(0.1f, float(now - s_readMs) / 1000.0f);
    s_readMs = now;
    s_pad = s_script.active() ? s_script.step(now) : readPad();
    s_sampledUs = pf::perf::now();
    const Layout layout = layoutOf(guestInt(GameState));
    if (layout != s_layout)
        s_blocked = s_pad.buttons;
    s_layout = layout;
    s_blocked &= s_pad.buttons;
    const unsigned held = s_pad.buttons & ~s_blocked;
    if (s_pad.touched)
        s_buttonsUsed = false;
    else if (held || std::fabs(s_pad.stick[0]) > 0.6f || std::fabs(s_pad.stick[1]) > 0.6f)
        s_buttonsUsed = true;
    const auto down = [held](Button b) { return (held >> b & 1) != 0; };

    memset(s_keys, 0, sizeof(s_keys));
    s_joyButtons = 0;
    s_axes[0] = s_axes[1] = 0.0f;
    const float steer = layout == Race ? float(down(Right)) - float(down(Left)) : 0.0f;
    // The D-pad takes a part of the lock at once, so that a tap steers in the very next picture, and the rest while it is held.
    // It comes back as quickly as the game's own control by keys (which needs 0.5 to 1.6 seconds to the full lock).
    if (steer == 0.0f)
        s_wheel -= std::max(-10.0f * dt, std::min(10.0f * dt, s_wheel));
    else
        s_wheel = steer * std::min(1.0f, std::max(0.3f, steer * s_wheel + 3.0f * dt));
    switch (layout)
    {
    case Menu:
    {
        const float x = s_pad.stick[0], y = s_pad.stick[1];
        // Start presses the button that leads on: "Next" and "Race" are at the same place of every page.
        static bool s_startHeld = false;
        if (down(Start) && !s_startHeld && guestInt(GameState) == 5 && s_tap.phase == Tap::Idle)
        {
            s_tap = Tap();
            s_tap.phase = Tap::Move;
            s_tap.x = 0.65f * float(guestInt(MenuWidth));
            s_tap.y = 0.91f * float(guestInt(MenuHeight));
        }
        s_startHeld = down(Start);
        const bool sideways = std::fabs(x) > std::fabs(y);
        const bool left = down(Left) || (sideways && x < -0.6f), right = down(Right) || (sideways && x > 0.6f);
        s_keys[UpArrow] = down(Up) || (!sideways && y < -0.6f);
        s_keys[DownArrow] = down(Down) || (!sideways && y > 0.6f);
        s_keys[Enter] = down(Cross) || s_tapped;
        if (port::onOptionsPage())
            changeOption(left, right);
        else
        {
            s_keys[LeftArrow] = left;
            s_keys[RightArrow] = right;
        }
        s_keys[Escape] = down(Circle) || (down(Start) && guestInt(GameState) >= 0x15);
        break;
    }
    case Race:
    {
        const bool accelerate = down(Cross) || down(R), brake = down(Square) || down(L), hand = down(Circle);
        s_keys[Numpad8] = accelerate;
        s_keys[Numpad2] = brake;
        s_keys[Numpad0] = hand;
        s_keys[UpArrow] = down(Up);
        s_keys[DownArrow] = down(Down);
        s_keys[LeftArrow] = down(Left) || s_pad.stick[0] < -0.35f;      // the stick steers in the keyboard mode too
        s_keys[RightArrow] = down(Right) || s_pad.stick[0] > 0.35f;
        s_keys[KeyF2] = down(Triangle);
        s_keys[KeyH] = down(Select);
        s_keys[Escape] = down(Start);
        s_joyButtons = unsigned(brake) << 1 | unsigned(accelerate) << 2 | unsigned(hand) << 3;
        s_axes[0] = std::fabs(s_wheel) > 0.01f ? std::copysign(0.1f + 0.5f * std::fabs(s_wheel), s_wheel) : shape(s_pad.stick[0]);
        s_axes[1] = shape(s_pad.stick[1]);
        break;
    }
    case Film:
        s_keys[Escape] = down(Cross) || down(Circle) || down(Start);
        break;
    case Wait:
        break;
    }
}

void followTouch()      // at each poll of the mouse
{
    const float width = float(guestInt(MenuWidth)), height = float(guestInt(MenuHeight));
    if (guestInt(GameState) != 5 || width < 1.0f || height < 1.0f)      // the pause menu has no pointer
    {
        s_tap.phase = Tap::Idle;
        s_tapped = false;
        return;
    }
    // The pointer starts on the first line of the main menu, where the D-pad expects it.
    static bool s_placed = false;
    if (!s_placed && guestInt(GameState) == 5)
    {
        s_placed = true;
        s_tap.x = 0.49f * width;
        s_tap.y = 0.38f * height;
        s_tap.phase = Tap::Move;
        s_tap.wait = s_tap.tries = 0;
        s_tap.click = false;
    }
    if (s_pad.touched)
    {
        s_tap.click = true;
        s_tap.x = s_pad.touch[0] * width;
        s_tap.y = s_pad.touch[1] * height;
        if (s_tap.phase == Tap::Idle)
        {
            s_tap.phase = Tap::Move;
            s_tap.wait = s_tap.tries = 0;
        }
    }
    const int dx = int(s_tap.x) - guestInt(PointerX), dy = int(s_tap.y) - guestInt(PointerY);
    const bool there = std::abs(dx) <= 1 && std::abs(dy) <= 1;
    switch (s_tap.phase)
    {
    case Tap::Idle:
        s_tapped = false;
        break;
    case Tap::Move:
        if (there || s_tap.tries > 12)
        {
            s_tap.phase = s_tap.click ? Tap::Down : Tap::Idle;
            s_tap.wait = 0;
        }
        else if (s_tap.wait-- <= 0)
        {
            s_mouse[0] += dx;
            s_mouse[1] += dy;
            s_tap.wait = 2;
            ++s_tap.tries;
        }
        break;
    case Tap::Down:
        if (s_tap.wait-- > 0)
            break;
        s_tapped = true;            // the game has drawn a picture with the pointer there, so the button under it is lit
        s_tap.phase = Tap::Held;
        s_tap.wait = 1;
        break;
    case Tap::Held:
        if (s_tap.wait-- > 0)
            break;
        if (!s_pad.touched)
        {
            s_tapped = false;
            s_tap.phase = Tap::Idle;
        }
        else if (!there)
        {
            s_mouse[0] += dx;
            s_mouse[1] += dy;
            s_tap.wait = 2;
        }
        break;
    }
}

}

Input::Input(Kind kind) : m_kind(kind) {}

const char* Input::name() const
{
    return m_kind == Keyboard ? "Keyboard" : m_kind == Mouse ? "Mouse" : "Vita controls";
}

const std::vector<Input::Object>& Input::objects() const
{
    static const x86::reg32 XAxis = 0xA36D02E0, YAxis = 0xA36D02E1, ButtonGuid = 0xA36D02F0, Key = 0x55728220;
    static const x86::reg32 RelativeAxis = 1, AbsoluteAxis = 2, PushButton = 4;
    static std::vector<Object> s_objects[3];
    std::vector<Object>& list = s_objects[m_kind - Mouse];
    if (!list.empty())
        return list;
    if (m_kind == Keyboard)
    {
        for (const KeyName& key : s_keyNames)
            list.push_back(Object{ Key, PushButton | x86::reg32(key.code) << 8, key.name });
        return list;
    }
    const x86::reg32 axis = m_kind == Mouse ? RelativeAxis : AbsoluteAxis;
    list.push_back(Object{ XAxis, axis, "X-axis" });
    list.push_back(Object{ YAxis, axis | 1 << 8, "Y-axis" });
    for (int i = 0; i < (m_kind == Mouse ? MouseButtons : JoystickButtons); ++i)
        list.push_back(Object{ ButtonGuid, PushButton | x86::reg32(i) << 8, s_buttonNames[i] });
    return list;
}

void Input::update()
{
    pf::LwLockGuard guard(s_mutex);
    readLocked();
}

void Input::poll()
{
    pf::LwLockGuard guard(s_mutex);
    readLocked();
    if (!s_frameUs)
        s_frameUs = s_sampledUs;
    if (m_kind == Mouse)
        followTouch();
}

x86::sreg32 Input::value(const Object& object) const
{
    const x86::reg32 instance = object.type >> 8 & 0xffff;
    const bool isAxis = (object.type & 3) != 0;
    pf::LwLockGuard guard(s_mutex);
    if (m_kind == Keyboard)
        return s_keys[instance & 0xff];
    if (m_kind == Mouse)
        return isAxis ? x86::sreg32(std::floor(s_mouse[instance & 1])) : 0;
    if (!isAxis)
        return s_joyButtons >> instance & 1;
    const Axis& axis = m_axes[instance & 1];
    const float centre = (float(axis.minimum) + float(axis.maximum)) * 0.5f;
    return x86::sreg32(std::lround(centre + s_axes[instance & 1] * (float(axis.maximum) - centre)));
}

}

namespace port
{

// When the pad was read for the picture that is now finished; 0 if the game did not ask.
uint32_t takeInputTime()
{
    const uint32_t time = win32::s_frameUs;
    win32::s_frameUs = 0;
    return time;
}

bool buttonsUsed()
{
    return win32::s_buttonsUsed;
}

// Moves the pointer of the menu there, without a click.
void movePointer(int x, int y)
{
    using namespace win32;
    pf::LwLockGuard guard(s_mutex);
    if (s_tap.phase != Tap::Idle)
        return;
    s_tap = Tap();
    s_tap.phase = Tap::Move;
    s_tap.x = float(x);
    s_tap.y = float(y);
    s_tap.click = false;
}

}
