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
//
// Pages. What makes no sense on the Vita is taken off its page when that opens: "Exit" on the first one (a game is closed from the
// home screen), and on the Options page everything but the sounds (the other settings are fixed, main.cpp).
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
uint32_t s_names[6];                // and a sum of their names: after a race a page is in the list before it has its name
bool s_options, s_main;             // the Options page or the first page is open

// A page keeps its objects in a ring: the next and the last one are named in the words at Link of each, and at Children of the page.
const x86::reg32 Children = 0xf0, Link = 0x24, NameOfObject = 0x44, Area = 0xf0;       // Area: left, top, right and bottom in the picture

// Calls do(object, name) for all objects of a page; do may take the object out.
template<class Do> void forObjects(WinApplication* app, x86::reg32 page, const Do& visit)
{
    const x86::reg32 head = page + Children;
    for (x86::reg32 at = app->getMemory<x86::reg32>(head), next, count = 0; at != head && count < 200; at = next, ++count)
    {
        next = app->getMemory<x86::reg32>(at);
        visit(at - Link, &app->getMemory<char>(at - Link + NameOfObject));
    }
}

bool takeOff(WinApplication* app, x86::reg32 page, std::initializer_list<const char*> names)       // false: nothing left to do
{
    bool found = false;
    forObjects(app, page, [&](x86::reg32 object, const char* name) {
        for (const char* unwanted : names)
            if (!strcmp(name, unwanted))
            {
                const x86::reg32 at = object + Link, next = app->getMemory<x86::reg32>(at), last = app->getMemory<x86::reg32>(at + 4);
                app->getMemory<x86::reg32>(last) = next;
                app->getMemory<x86::reg32>(next + 4) = last;
                app->getMemory<x86::reg32>(at) = app->getMemory<x86::reg32>(at + 4) = at;       // a ring of its own: it can be taken out again
                found = true;
                return;
            }
    });
    return found;
}

// The lines that stay on the Options page move down, over the room that has become free: by so many points of the 640x480 menu. An
// object has its place in the menu's space at Position (the second number goes up), the box around it at Box (two corners), and
// where that is in the picture at Area (left, top, right, bottom). What is drawn of it hangs on the node at Node: its frame has the
// place once more, and Refresh works out the rest of the node.
void spreadOptions(WinApplication* app, x86::CPU& cpu, x86::reg32 page)
{
    const x86::reg32 Project = 0x4620c0, Refresh = 0x457360, Camera = 0x4e36b0;
    const x86::reg32 Node = 0x18, Box = 0x2c, Position = 0xd8, Frame = 4, PositionInFrame = 0x7c, Moved = 0x89;
    // "SFX" and the engine have titles of the same name: the higher one is that of "SFX".
    const struct { const char* name; float above; int down; } s_lines[] =
    {
        { "CAR_VOICES_TITLE_BTN", -100, 50 }, { "VOICES", -100, 50 }, { "CAR_ENG_TITLE_BTN", 15, 72 }, { "SFX", -100, 72 },
        { "CAR_ENG_TITLE_BTN", -100, 95 }, { "CAR_ENGINE", -100, 95 }, { "MUSIC_TITLE_BUTTON", -100, 117 }, { "GAME_MUSIC", -100, 117 },
    };
    forObjects(app, page, [&](x86::reg32 object, const char* name) {
        float* const position = &app->getMemory<float>(object + Position);
        for (const auto& line : s_lines)
        {
            if (strcmp(name, line.name) || position[1] < line.above)
                continue;
            // How many points one unit is there: the game works out where two places are in the picture.
            float y[2];
            for (int i = 0; i < 2; ++i)
            {
                cpu.esp -= 20;
                const x86::reg32 at = cpu.esp;
                const float place[3] = { position[0], position[1] - 10.0f * i, position[2] };
                memcpy(&app->getMemory<float>(at), place, sizeof(place));
                call(app, cpu, Project, { app->getMemory<x86::reg32>(Camera), at, at + 12, at + 16 });
                y[i] = app->getMemory<float>(at + 16);
                cpu.esp += 20;
            }
            if (!(y[1] - y[0] > 1.0f))
                return;
            const float units = float(line.down) * 10.0f / (y[1] - y[0]);
            const x86::reg32 node = app->getMemory<x86::reg32>(object + Node), frame = app->getMemory<x86::reg32>(node + Frame);
            (&app->getMemory<float>(frame + PositionInFrame))[1] -= units;
            app->getMemory<x86::reg8>(frame + Moved) = 1;
            call(app, cpu, Refresh, { node });
            position[1] -= units;
            (&app->getMemory<float>(object + Box))[1] -= units;
            (&app->getMemory<float>(object + Box))[4] -= units;
            app->getMemory<x86::sreg32>(object + Area + 4) += line.down;
            app->getMemory<x86::sreg32>(object + Area + 12) += line.down;
            return;
        }
    });
}

// A line of the Options page has two buttons, the title and the switch, and only the switch does something. So the pointer goes there.
void aimAtSwitch(WinApplication* app, x86::reg32 page)
{
    const int x = app->getMemory<x86::sreg32>(PointerX), y = app->getMemory<x86::sreg32>(PointerY);
    forObjects(app, page, [&](x86::reg32 object, const char* name) {
        const int* const area = &app->getMemory<int>(object + Area);
        for (const char* line : { "VOICES", "SFX", "CAR_ENGINE", "GAME_MUSIC" })
            if (!strcmp(name, line) && y >= area[1] && y < area[3] && (x < area[0] || x >= area[2]))
                port::movePointer((area[0] + area[2]) / 2, y);
    });
}

void focus(WinApplication* app, x86::CPU& cpu, uint32_t now)
{
    static uint32_t s_changedMs = 0;
    static bool s_done = true;
    const auto word = [app](x86::reg32 address) -> x86::reg32 { return app->getMemory<x86::reg32>(address); };
    x86::reg32 pages[6] = {};
    uint32_t names[6] = {};
    for (x86::reg32 i = 0; i < 6 && i <= word(Pages); ++i)
    {
        pages[i] = word(Pages + 4 * i);
        names[i] = 2166136261u;
        for (const char* c = &app->getMemory<char>(pages[i] + NameOfPage); i && *c && c < &app->getMemory<char>(pages[i] + NameOfPage + 32); ++c)
            names[i] = (names[i] ^ uint8_t(*c)) * 16777619u;
    }
    if (memcmp(pages, s_pages, sizeof(pages)) || memcmp(names, s_names, sizeof(names)))
    {
        memcpy(s_pages, pages, sizeof(pages));
        memcpy(s_names, names, sizeof(names));
        s_options = s_main = false;
        for (x86::reg32 i = 1; i < 6 && i <= pages[0]; ++i)
        {
            const char* const name = &app->getMemory<char>(pages[i] + NameOfPage);
            if (!strcmp(name, "FRAME_MAIN"))
                takeOff(app, pages[i], { "BUTTON_EXIT" });
            if (!strcmp(name, "FRAME_OPTION")
                && takeOff(app, pages[i], { "GAME_CONTROLS", "CONTROLS_TITLE_BUTTON", "GAME_RESOLUTION", "RESOLUTION_TITLE_BUTTON", "GAME_ADAPTER",
                                            "ADAPTER_TITLE_BUTTON", "GAME_DETAILS", "DETAILS_TITLE_BUTTON", "DUMMY" }))
                spreadOptions(app, cpu, pages[i]);
            s_main |= i == 1 && !strcmp(name, "FRAME_MAIN");
            s_options |= i == 1 && !strcmp(name, "FRAME_OPTION");
        }
        s_changedMs = now;
        s_done = false;
        return;
    }
    if (s_options && s_done)
        aimAtSwitch(app, pages[1]);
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
        { "FRAME_MAIN", 49, 38 }, { "FRAME_OPTION", 52, 39 }, { "FRAME_SUCCESSFINISHCHAMP", 21, 91 }, { "FRAME_BADFINISHCHAMP", 21, 91 },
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
    // The game lets 20 ms pass between two pictures of a race, and more in the menus. Here the rhythm is kept elsewhere (pace.cpp),
    // so the times of the last picture are set back to long ago.
    const x86::reg32 LastInRace = 0x4dada4, LastInMenu = 0x4e36a0;
    if (!port::recording())
    {
        app->getMemory<x86::reg32>(LastInRace) = 0;
        app->getMemory<double>(LastInMenu) = 0.0;
    }
    // Escape on the first page leads to the credits, and after them the program ends. Circle is kept from that (input.cpp), and should
    // the game want to end all the same, the menu opens again.
    const x86::reg32 CreditsState = 4, ChangeState = 0x4195f0;
    if (word(GameState) == CreditsState)
    {
        pf::logInfo("menu: opens again instead of the credits");
        call(app, cpu, ChangeState, { MenuState });
    }
    port::preload::follow(word(GameState));
    if (word(GameState) != MenuState)
    {
        memset(s_pages, 0, sizeof(s_pages));
        memset(s_names, 0, sizeof(s_names));
        s_options = s_main = false;
        return;
    }
    save(app, cpu, now);
    focus(app, cpu, now);
}

}

namespace port { bool onOptionsPage() { return win32::s_options; } bool canGoBack() { return win32::s_pages[0] && !win32::s_main; } }
