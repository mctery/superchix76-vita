// What the port adds to the game's main loop, at the point where it asks for the next window message and has nothing else
// going on: so functions of the game may be called from here.
//
// Saving. The game itself writes its settings and progress (hcgs.ini, gameprgs.bin) only on its way out through "Exit", but
// on the Vita a game is mostly closed from the home screen, which ends it at once. So when something they hold has changed,
// the game's own two functions that write them are called here.
//
// Pointer. The menus are made for a mouse: what its pointer is over lights up and can be pressed. The Vita has no mouse, so the
// pointer is not drawn (hidePointer), and when the page has changed it goes to the thing the player will most likely want:
// "Next" or "Race" where there is one, else the nearest button. Cross and the D-pad work from there.
#include "did3d.h"
#include "preload.h"
#include "record.h"
#include <lib/winapp.h>
#include <platform/log.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <x86.h>

namespace port { bool buttonsUsed(); void movePointer(int x, int y); }      // input.cpp

namespace win32
{

namespace
{

// WinMain's loop keeps the addresses of the four message functions (these words of the import table) in registers, so a call
// of PeekMessageA can be told from those of other loops.
const x86::reg32 GetMessageImport = 0x4ae254, TranslateImport = 0x4ae258, DispatchImport = 0x4ae25c;
const x86::reg32 GameState = 0x4db274, MenuState = 5;
// The Options page keeps its switches to itself until the menu is left. The game then goes through the list of the menu's
// objects with TakeSwitches, which puts them into Settings.
const x86::reg32 ForEachObject = 0x44a640, Objects = 0x4e36c8, TakeSwitches = 0x42d6d0, Settings = 0x4dadb8;

struct Saved
{
    const char* name;
    x86::reg32 write;                                   // the game's function, no arguments
    x86::reg32 words[9];                                // what it saves; 0 ends the list
    x86::reg32 written[9], seen[9];
};

Saved s_saved[] =
{
    // Detail, music, engine, effects, voices, controls, and the three numbers of the screen mode.
    { "settings", 0x410130, { 0x4dadb8, 0x4dadd4, 0x4dadd8, 0x4daddc, 0x4dade0, 0x4dae3c, 0x4da920, 0x4dab24, 0x4dab28 }, {}, {} },
    // Points at the start of the championship, races unlocked, everything won.
    { "progress", 0x418d60, { 0x4dae4c, 0x4dae54, 0x4dae58 }, {}, {} },
};

// Calls a function of the game, with C's way of passing arguments. The translation leaves out putting back ebx, esi, edi and
// ebp in cpu where every caller it knows keeps them itself, so the port has to do the same.
void call(WinApplication* app, x86::CPU& cpu, x86::reg32 function, std::initializer_list<x86::reg32> arguments)
{
    const x86::reg32 ebx = cpu.ebx, esi = cpu.esi, edi = cpu.edi, ebp = cpu.ebp, esp = cpu.esp;
    cpu.esp -= 4 + 4 * x86::reg32(arguments.size());
    x86::reg32 slot = cpu.esp;
    app->getMemory<x86::reg32>(slot) = 0;
    for (x86::reg32 argument : arguments)
        app->getMemory<x86::reg32>(slot += 4) = argument;
    cpu.ip = function;
    app->dynamic_call(function, cpu);
    cpu.ebx = ebx, cpu.esi = esi, cpu.edi = edi, cpu.ebp = ebp, cpu.esp = esp;
}

// The pages that are open (the first word is their number), the search for the nearest button in a direction, and the pointer.
const x86::reg32 Pages = 0x4e3768, NearestButton = 0x44ee60, PointerX = 0x4e3eec, PointerY = 0x4e3ef0;
const x86::reg32 MenuWidth = 0x4e3efc, MenuHeight = 0x4e3ee8, NameOfPage = 0x44;

struct Button { bool found; int x, y, distance; };

// The button next to a place, by the game's own search, which looks from there in one direction.
Button nearestButton(WinApplication* app, x86::CPU& cpu, int x, int y)
{
    Button best = { false, x, y, 0x7fffffff };
    for (int i = 0; i < 4; ++i)
    {
        // From (x, y), direction, smallest offset and distance so far, found, centre of the button found. The search starts a
        // point away from the place, so that the button there counts.
        const int step[4][2] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 } };
        const int search[9] = { x - 1, y - 1, step[i][0], step[i][1], 100000, 100000 * 100, 0, 0, 0 };
        cpu.esp -= sizeof(search);
        const x86::reg32 at = cpu.esp;
        for (int k = 0; k < 9; ++k)
            app->getMemory<x86::reg32>(at + 4 * k) = x86::reg32(search[k]);
        call(app, cpu, NearestButton, { at });
        const auto result = [app, at](int k) -> int { return int(app->getMemory<x86::reg32>(at + 4 * k)); };
        if (result(6) && result(5) < best.distance)
            best = Button{ true, result(7), result(8), result(5) };
        cpu.esp += sizeof(search);
    }
    return best;
}

x86::reg32 s_pages[6];              // the pages at the last look; cleared outside the menu, as a new page may get an old address
bool s_options;                     // the Options page is open

void focus(WinApplication* app, x86::CPU& cpu, uint32_t now)
{
    static uint32_t s_changedMs = 0;
    static bool s_done = true;
    const auto word = [app](x86::reg32 address) -> x86::reg32 { return app->getMemory<x86::reg32>(address); };
    x86::reg32 pages[6] = {};
    for (x86::reg32 i = 0; i < 6 && i <= word(Pages); ++i)
        pages[i] = word(Pages + 4 * i);
    if (memcmp(pages, s_pages, sizeof(pages)))
    {
        memcpy(s_pages, pages, sizeof(pages));
        s_options = pages[0] && !strncmp(&app->getMemory<char>(pages[1] + NameOfPage), "FRAME_OPTION", 12);
        s_changedMs = now;
        s_done = false;
        return;
    }
    if (s_done || now - s_changedMs < 500)          // the page slides in first
        return;
    s_done = true;
    if (!pages[0] || !port::buttonsUsed())
        return;
    const char* name = &app->getMemory<char>(pages[1] + NameOfPage);
    const int width = int(word(MenuWidth)), height = int(word(MenuHeight)), x = int(word(PointerX)), y = int(word(PointerY));
    // Where the page has the button that leads on, in hundredths: "Rally Race", the first option, "Go!" and "Retry", "Next".
    const struct { const char* name; int x, y; } s_wanted[] =
    {
        { "FRAME_MAIN", 49, 38 }, { "FRAME_OPTION", 52, 28 }, { "FRAME_SUCCESSFINISHCHAMP", 21, 91 }, { "FRAME_BADFINISHCHAMP", 21, 91 },
        { "", 65, 91 },
    };
    int wanted = 0;
    while (strncmp(name, s_wanted[wanted].name, strlen(s_wanted[wanted].name)))
        ++wanted;
    const int wantedX = s_wanted[wanted].x * width / 100, wantedY = s_wanted[wanted].y * height / 100;
    Button best = nearestButton(app, cpu, wantedX, wantedY);
    if (!best.found || std::abs(best.x - wantedX) > width * 9 / 100 || std::abs(best.y - wantedY) > height * 6 / 100)
        best = nearestButton(app, cpu, x, y);
    pf::logInfo("menu: page %.32s, pointer %d %d to %d %d", name, x, y, best.x, best.y);
    if (best.found)
        port::movePointer(best.x, best.y);
}

void save(WinApplication* app, x86::CPU& cpu, uint32_t now)
{
    static bool s_started = false;
    static uint32_t s_lookMs = 0;
    if (now - s_lookMs < 500)
        return;
    s_lookMs = now;
    const auto word = [app](x86::reg32 address) -> x86::reg32 { return app->getMemory<x86::reg32>(address); };
    if (word(Objects) && word(Objects) != Objects)
        call(app, cpu, ForEachObject, { TakeSwitches, Settings, 0 });
    for (Saved& saved : s_saved)
    {
        x86::reg32 current[9] = {};
        for (int i = 0; i < 9 && saved.words[i]; ++i)
            current[i] = word(saved.words[i]);
        const bool settled = !memcmp(current, saved.seen, sizeof(current));     // twice the same: the player has stopped
        memcpy(saved.seen, current, sizeof(current));
        if (!s_started)
            memcpy(saved.written, current, sizeof(current));
        if (!settled || !memcmp(current, saved.written, sizeof(current)))
            continue;
        memcpy(saved.written, current, sizeof(current));
        call(app, cpu, saved.write, {});
        pf::logInfo("autosave: %s written", saved.name);
    }
    s_started = true;
}

}

// The game draws its pointer as a square picture of this size, set when a menu is made: at size 0 nothing is drawn.
void hidePointer(WinApplication* app)
{
    const x86::reg32 PointerSize = 0x4e3f20;
    app->getMemory<x86::reg32>(PointerSize) = 0;
}

void mainLoop(WinApplication* app, x86::CPU& cpu, uint32_t now)
{
    const auto word = [app](x86::reg32 address) -> x86::reg32 { return app->getMemory<x86::reg32>(address); };
    port::snapshot(word(GameState));
    did3d::showChanges(app, cpu);
    if (cpu.edi != word(GetMessageImport) || cpu.ebx != word(TranslateImport) || cpu.ebp != word(DispatchImport))
        return;
    port::preload::follow(word(GameState));
    if (word(GameState) != MenuState)
    {
        memset(s_pages, 0, sizeof(s_pages));
        s_options = false;
        return;
    }
    save(app, cpu, now);
    focus(app, cpu, now);
}

}

namespace port { bool onOptionsPage() { return win32::s_options; } }
