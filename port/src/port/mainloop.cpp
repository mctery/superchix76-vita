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

namespace port { bool buttonsUsed(); void movePointer(int x, int y); }

namespace win32
{

namespace
{

const x86::reg32 GetMessageImport = 0x4ae254, TranslateImport = 0x4ae258, DispatchImport = 0x4ae25c;
const x86::reg32 GameState = 0x4db274, MenuState = 5;
const x86::reg32 ForEachObject = 0x44a640, Objects = 0x4e36c8, TakeSwitches = 0x42d6d0, Settings = 0x4dadb8;

struct Saved
{
    const char* name;
    x86::reg32 write;
    x86::reg32 words[9];
    x86::reg32 written[9], seen[9];
};

Saved s_saved[] =
{
    { "settings", 0x410130, { 0x4dadb8, 0x4dadd4, 0x4dadd8, 0x4daddc, 0x4dade0, 0x4dae3c, 0x4da920, 0x4dab24, 0x4dab28 }, {}, {} },
    { "progress", 0x418d60, { 0x4dae4c, 0x4dae54, 0x4dae58 }, {}, {} },
};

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

const x86::reg32 Pages = 0x4e3768, NearestButton = 0x44ee60, PointerX = 0x4e3eec, PointerY = 0x4e3ef0;
const x86::reg32 MenuWidth = 0x4e3efc, MenuHeight = 0x4e3ee8, NameOfPage = 0x44;

struct Button { bool found; int x, y, distance; };

Button nearestButton(WinApplication* app, x86::CPU& cpu, int x, int y)
{
    Button best = { false, x, y, 0x7fffffff };
    for (int i = 0; i < 4; ++i)
    {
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

x86::reg32 s_pages[6];
uint32_t s_names[6];
bool s_options, s_main;

const x86::reg32 Children = 0xf0, Link = 0x24, NameOfObject = 0x44, Area = 0xf0;

template<class Do> void forObjects(WinApplication* app, x86::reg32 page, const Do& visit)
{
    const x86::reg32 head = page + Children;
    for (x86::reg32 at = app->getMemory<x86::reg32>(head), next, count = 0; at != head && count < 200; at = next, ++count)
    {
        next = app->getMemory<x86::reg32>(at);
        visit(at - Link, &app->getMemory<char>(at - Link + NameOfObject));
    }
}

bool takeOff(WinApplication* app, x86::reg32 page, std::initializer_list<const char*> names)
{
    bool found = false;
    forObjects(app, page, [&](x86::reg32 object, const char* name) {
        for (const char* unwanted : names)
            if (!strcmp(name, unwanted))
            {
                const x86::reg32 at = object + Link, next = app->getMemory<x86::reg32>(at), last = app->getMemory<x86::reg32>(at + 4);
                app->getMemory<x86::reg32>(last) = next;
                app->getMemory<x86::reg32>(next + 4) = last;
                app->getMemory<x86::reg32>(at) = app->getMemory<x86::reg32>(at + 4) = at;
                found = true;
                return;
            }
    });
    return found;
}

void spreadOptions(WinApplication* app, x86::CPU& cpu, x86::reg32 page)
{
    const x86::reg32 Project = 0x4620c0, Refresh = 0x457360, Camera = 0x4e36b0;
    const x86::reg32 Node = 0x18, Box = 0x2c, Position = 0xd8, Frame = 4, PositionInFrame = 0x7c, Moved = 0x89;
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
    if (s_done || now - s_changedMs < 500)
        return;
    s_done = true;
    if (!pages[0] || !port::buttonsUsed())
        return;
    const char* name = &app->getMemory<char>(pages[1] + NameOfPage);
    const int width = int(word(MenuWidth)), height = int(word(MenuHeight)), x = int(word(PointerX)), y = int(word(PointerY));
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
        const bool settled = !memcmp(current, saved.seen, sizeof(current));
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
    const x86::reg32 LastInRace = 0x4dada4, LastInMenu = 0x4e36a0;
    if (!port::recording())
    {
        app->getMemory<x86::reg32>(LastInRace) = 0;
        app->getMemory<double>(LastInMenu) = 0.0;
    }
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
