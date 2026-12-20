// build.py --trace <part of a generated file name>,... builds those files so that each function of them reports here. The
// log shows the calls on the guest's first thread: address, nesting, result and the four arguments, at most 6 per
// function and only while the game loads a level (its states 6 to 11).
//
// stack_check=1 in sc76.cfg changes the report: a call must find the guest's stack pointer the same distance below the
// entry of its caller each time the caller makes it. Calls that do not are logged; a Windows or COM function that removes
// another number of arguments than the game pushed shows up this way at the next call of its caller.
//
// number_check=1 watches the velocity, spin, position and forces of the eight cars at every call and reports the first value
// that is not a number (or absurdly large) with the functions the game is in.
//
// profile=1 looks about 2000 times a second which function the guest's first thread is in while it races (state f), and logs
// the functions it is found in most when the race is left or paused: alone, and with what they call. profile_states=<bits> looks
// in other states of the game instead: 4032 (6 to 11) while a track loads, 15 (0 to 3) while the game starts.
#include <lib/guest.h>
#include <lib/winapp.h>
#include <platform/config.h>
#include <platform/log.h>
#include <psp2/kernel/threadmgr.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>

#define QUIET __attribute__((no_instrument_function))

namespace win32
{
static const WinApplication* s_app = nullptr;
static uintptr_t s_stack = 0, s_stackSize = 0;  // Of the guest's first thread: asking for the thread id is slow.
static int s_depth = 0;
static std::unordered_map<void*, std::pair<x86::reg32, int>> s_functions;
static bool s_checkStack = false, s_checkNumbers = false, s_profile = false;

// stack_check: the functions the guest is in, by their host frames, and the stack distance of each call in this program.
struct Frame { uintptr_t host; void* function; x86::reg32 esp; };
static Frame s_frames[4096];
static const uintptr_t CodeStart = 0x81000000, CodeSize = 0x700000;
static int32_t* s_distances = nullptr;
static int s_reports = 0;
static void* s_solverCode = nullptr;
static void* s_normaliseCode = nullptr;
static void* s_carCode = nullptr;           // the step of one car

// profile: the functions the guest is in, and how often each was found alone (at the top) and at all.
static void* volatile s_inside[512];
static volatile int s_level = 0;
struct Found { void* function; unsigned alone, any, drawing; };    // drawing: alone, while the game draws the picture
static Found s_found[4096];
static unsigned s_looks = 0, s_states = 1u << 0xf;
static void* s_drawCode = nullptr;          // draws the scene

QUIET static Found& foundOf(void* function)
{
    unsigned at = unsigned(uintptr_t(function) >> 1) * 2654435761u >> 20;
    while (s_found[at].function && s_found[at].function != function)
        at = (at + 1) % 4096;
    s_found[at].function = function;
    return s_found[at];
}

QUIET static void reportProfile()
{
    for (int kind = 0; kind < 2; ++kind)
    {
        std::vector<Found> list;
        for (const Found& f : s_found)
            if (f.function)
                list.push_back(f);
        std::sort(list.begin(), list.end(), [kind](const Found& a, const Found& b) { return kind ? a.any > b.any : a.alone > b.alone; });
        for (size_t i = 0; i < list.size() && i < (kind ? 250u : 130u); ++i)
            pf::logInfo("profile: %s %06x %5.1f%%, %3.0f%% of it drawing", kind ? "with callees" : "alone",
                        unsigned(s_app->addressOf(MethodPtr(uintptr_t(list[i].function)))),
                        (kind ? list[i].any : list[i].alone) * 100.0 / s_looks, list[i].drawing * 100.0 / std::max(1u, list[i].alone));
    }
    pf::logInfo("profile: %u looks", s_looks);
    memset(s_found, 0, sizeof(s_found));
    s_looks = 0;
}

QUIET static int lookAround(SceSize, void*)
{
    for (;;)
    {
        sceKernelDelayThread(480);
        x86::reg32 state;
        memcpy(&state, g_guestBase + 0x4db274, 4);
        const int level = s_level;
        if (state > 31 || !(s_states >> state & 1))
        {
            if (s_looks > 500)
                reportProfile();
            continue;
        }
        ++s_looks;
        bool drawing = false;
        for (int i = 0; i < level && i < 512 && !drawing; ++i)
            drawing = s_inside[i] == s_drawCode;
        for (int i = level - 1; i >= 0 && i >= level - 40; --i)
        {
            void* const function = s_inside[i & 511];
            bool repeated = false;
            for (int k = level - 1; k > i && !repeated; --k)
                repeated = s_inside[k & 511] == function;
            if (!function || repeated)
                continue;
            Found& found = foundOf(function);
            ++found.any;
            found.alone += i == level - 1;
            found.drawing += i == level - 1 && drawing;
        }
    }
    return 0;
}

static void* codeOf(WinApplication& app, x86::reg32 address)
{
    const MethodPtr method = app.replaceMethod(address, nullptr);
    app.replaceMethod(address, method);
    return reinterpret_cast<void*>(uintptr_t(method));
}

void traceFunctions(WinApplication& app)
{
    SceKernelThreadInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (sceKernelGetThreadInfo(sceKernelGetThreadId(), &info) < 0)
        return;
    s_stack = uintptr_t(info.stack);
    s_stackSize = info.stackSize;
    s_checkStack = pf::Config::getBool("stack_check", false);
    s_checkNumbers = pf::Config::getBool("number_check", false);
    s_profile = pf::Config::getBool("profile", false);
    s_states = unsigned(pf::Config::getInt("profile_states", 1 << 0xf));
    if (s_profile)
    {
        s_drawCode = codeOf(app, 0x446d40);
        const SceUID thread = sceKernelCreateThread("profile", &lookAround, 64, 64 * 1024, 0, 0, nullptr);
        if (thread >= 0)
            sceKernelStartThread(thread, 0, nullptr);
    }
    if (s_checkNumbers)
    {
        s_solverCode = codeOf(app, 0x430090);
        s_normaliseCode = codeOf(app, 0x46d5c0);
        s_carCode = codeOf(app, 0x42f2f0);
    }
    if (s_checkStack)
        s_distances = static_cast<int32_t*>(calloc(CodeSize / 2, sizeof(int32_t)));
    s_app = &app;
}

QUIET static bool onGuestThread() { return s_app && uintptr_t(__builtin_frame_address(0)) - s_stack < s_stackSize; }

QUIET static void enterChecked(void* function, void* site)
{
    const uintptr_t host = uintptr_t(__builtin_frame_address(0));
    while (s_depth > 0 && s_frames[s_depth - 1].host <= host)
        --s_depth;                                              // left without passing the exit hook
    const x86::reg32 esp = s_app->mainCpu().esp;
    const uintptr_t place = (uintptr_t(site) & ~uintptr_t(1)) - CodeStart;
    if (s_depth > 0 && place < CodeSize && s_distances)
    {
        const Frame& caller = s_frames[s_depth - 1];
        const int32_t distance = int32_t(caller.esp - esp);
        int32_t& expected = s_distances[place / 2];
        if (!expected)
            expected = distance;
        else if (distance != expected && ++s_reports <= 200)
        {
            pf::logError("stack: %06x calls %06x %d bytes higher (%d, %d before), state %x, host %08x",
                         unsigned(s_app->addressOf(MethodPtr(uintptr_t(caller.function)))),
                         unsigned(s_app->addressOf(MethodPtr(uintptr_t(function)))), int(expected - distance), int(distance),
                         int(expected), unsigned(*reinterpret_cast<const x86::reg32*>(g_guestBase + 0x4db274)), unsigned(uintptr_t(site)));
            expected = distance;
        }
    }
    if (s_depth < 4096)
        s_frames[s_depth++] = Frame{ host, function, esp };
}

// The words of a car that are watched, from its start: spin, velocity, forces; and its matrix by a pointer.
QUIET static void checkNumbers(void* function)
{
    static int s_found = 0;
    static const struct { x86::reg32 first, count; const char* name; } s_watched[] =
    {
        { 0x1090, 3, "velocity" }, { 0x15e8, 3, "spin" },
    };
    const auto word = [](x86::reg32 a) QUIET { x86::reg32 v; memcpy(&v, g_guestBase + a, 4); return v; };
    const auto bad = [](x86::reg32 v) QUIET { return (v & 0x7fffffff) > 0x49742400; };     // a million, infinity, not a number
    if (s_found >= 8 || word(0x4db274) != 0xf)
        return;
    // What the last call of the wheel contact solver (430090) was given: wheel offset, wheel speed, normal.
    static x86::reg32 s_given[10], s_solver = 0;
    if (function == s_solverCode)
    {
        const x86::reg32 esp = s_app->mainCpu().esp;
        s_solver = word(esp + 4);
        for (int v = 0; v < 3; ++v)
            for (int i = 0; i < 3; ++i)
                s_given[3 * v + i] = word(word(esp + 8 + 4 * v) + 4 * i);
    }
    if (function == s_normaliseCode)
    {
        static int s_zero = 0;
        const x86::reg32 esp = s_app->mainCpu().esp, v = word(esp + 4);
        if (!((word(v) | word(v + 4) | word(v + 8)) & 0x7fffffff) && ++s_zero <= 12)
            pf::logError("numbers: a zero vector to normalise, in %06x", unsigned(s_app->addressOf(MethodPtr(uintptr_t(s_frames[s_depth - 1].function)))));
    }
    // Within the step of a car: all its words and its matrix, for values that are not numbers.
    static x86::reg32 s_car = 0;
    if (function == s_carCode)
        s_car = word(s_app->mainCpu().esp + 4);
    bool inStep = false;
    for (int d = s_depth - 1; d >= 0 && d >= s_depth - 2; --d)
        inStep |= s_frames[d].function == s_carCode;
    if (inStep && s_car)
    {
        static int s_odd = 0;
        const auto odd = [](x86::reg32 v) QUIET { return (v & 0x7f800000) == 0x7f800000 && v != 0xffffffff; };
        const x86::reg32 matrix = word(s_car + 0x46e0);
        for (x86::reg32 a = 0; a < 0x1600 + 52 && s_odd < 12; a += 4)
        {
            const x86::reg32 at = a < 0x1600 ? s_car + a : matrix + a - 0x1600;
            if (!odd(word(at)))
                continue;
            ++s_odd;
            pf::logError("numbers: car %08x %s+%x = %08x, entering %06x from %06x", unsigned(s_car), a < 0x1600 ? "" : "matrix",
                         unsigned(a < 0x1600 ? a : a - 0x1600), unsigned(word(at)),
                         unsigned(s_app->addressOf(MethodPtr(uintptr_t(function)))),
                         unsigned(s_app->addressOf(MethodPtr(uintptr_t(s_frames[s_depth - 1].function)))));
            break;
        }
    }
    for (int i = 0; i < 8; ++i)
    {
        const x86::reg32 car = word(0x4dd124 + 4 * i);
        if (!car || car > 0x0c000000)
            continue;
        for (const auto& w : s_watched)
        {
            for (x86::reg32 n = 0; n < w.count; ++n)
            {
                const x86::reg32 at = car + w.first + 4 * n, v = word(at);
                if (!bad(v))
                    continue;
                ++s_found;
                pf::logError("numbers: car %d %s[%u] (%08x) = %08x, entering %06x", i, w.name, unsigned(n), unsigned(at), unsigned(v),
                             unsigned(s_app->addressOf(MethodPtr(uintptr_t(function)))));
                pf::logError("numbers: solver was given car %08x (this one %08x): %08x %08x %08x, %08x %08x %08x, %08x %08x %08x",
                             unsigned(s_solver), unsigned(car), unsigned(s_given[0]), unsigned(s_given[1]), unsigned(s_given[2]),
                             unsigned(s_given[3]), unsigned(s_given[4]), unsigned(s_given[5]), unsigned(s_given[6]),
                             unsigned(s_given[7]), unsigned(s_given[8]));
                for (x86::reg32 a = 0x1040; a < 0x1130; a += 32)
                    pf::logError("numbers: +%x %08x %08x %08x %08x %08x %08x %08x %08x", unsigned(a), unsigned(word(car + a)),
                                 unsigned(word(car + a + 4)), unsigned(word(car + a + 8)), unsigned(word(car + a + 12)),
                                 unsigned(word(car + a + 16)), unsigned(word(car + a + 20)), unsigned(word(car + a + 24)),
                                 unsigned(word(car + a + 28)));
                for (int d = s_depth - 1; d >= 0 && d > s_depth - 14; --d)
                    pf::logError("numbers:   in %06x", unsigned(s_app->addressOf(MethodPtr(uintptr_t(s_frames[d].function)))));
                return;
            }
        }
    }
}

QUIET static void exitChecked(void* function)
{
    for (int i = s_depth - 1; i >= 0 && i >= s_depth - 3; --i)
    {
        if (s_frames[i].function == function)
        {
            s_depth = i;
            break;
        }
    }
}

QUIET static bool wanted()
{
    if (!onGuestThread())
        return false;
    x86::reg32 state;
    memcpy(&state, g_guestBase + 0x4db274, 4);
    return state >= 6 && state <= 11;
}
}

using namespace win32;

extern "C" QUIET void __cyg_profile_func_enter(void* function, void* site)
{
    if (s_profile)
    {
        if (onGuestThread())
        {
            s_inside[s_level & 511] = function;
            s_level = s_level + 1;
        }
        return;
    }
    if (s_checkStack || s_checkNumbers)
    {
        if (onGuestThread())
        {
            if (s_checkNumbers)
                checkNumbers(function);
            enterChecked(function, site);
        }
        return;
    }
    if (wanted())
        ++s_depth;
}

extern "C" QUIET void __cyg_profile_func_exit(void* function, void*)
{
    if (s_profile)
    {
        if (onGuestThread())
            s_level = s_level - 1;
        return;
    }
    if (s_checkStack || s_checkNumbers)
    {
        if (onGuestThread())
            exitChecked(function);
        return;
    }
    if (!wanted())
        return;
    --s_depth;
    std::pair<x86::reg32, int>& entry = s_functions[function];
    if (!entry.first)
        entry.first = s_app->addressOf(MethodPtr(uintptr_t(function)));
    const int count = ++entry.second;
    if (count > 6 && (count & (count - 1)))  // After the first six, only the 8th, 16th, 32nd ... to show progress.
        return;
    const x86::CPU& cpu = s_app->mainCpu();
    pf::logInfo("function: %*s%06x = 0x%x (%d)", s_depth > 0 ? 2 * s_depth : 0, "", unsigned(entry.first), unsigned(cpu.eax), count);
}

// build.py --check-alignment: a float of a fast function (generate_sc76.py) that does not lie at a multiple of four.
namespace rc
{
void unaligned(x86::reg32 address, const char* function);
QUIET void unaligned(x86::reg32 address, const char* function)
{
    static const char* s_names[64];
    static int s_count[64];
    for (int i = 0; i < 64; ++i)
    {
        if (!s_names[i])
            s_names[i] = function;
        if (s_names[i] != function)
            continue;
        if (++s_count[i] <= 3)
            pf::logError("unaligned: %s, address %08x", function, unsigned(address));
        return;
    }
}
}
