// call_trace=<base>[,<base>...] in sc76.cfg logs the Windows functions a module calls (bases: 400000 the game, 500000
// d5use, 570000 d5usex, 5c0000 disw8r) with their arguments and results, the first 40 calls of each function.
// call_times=<base>[,<base>...] measures them instead: at each change of the game's state (0x4db274) the log shows how long
// the last one took and in which functions, with their numbers of calls.
#include <lib/winapp.h>
#include <platform/config.h>
#include <platform/log.h>
#include <psp2/kernel/processmgr.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

namespace win32
{

namespace
{
const int Slots = 1024, Limit = 40;
MethodPtr s_original[Slots];
const char* s_name[Slots];
int s_calls[Slots];

std::string argument(x86::reg32 value)
{
    char text[96];
    if (value >= 0x401000 && value < 0x0d000000)
    {
        const char* s = reinterpret_cast<const char*>(g_guestBase + value);
        int n = 0;
        while (n < 64 && s[n] >= 32 && s[n] < 127)
            ++n;
        if (n >= 2 && (s[n] == 0 || n == 64))
        {
            snprintf(text, sizeof(text), "\"%.*s\"", n, s);
            return text;
        }
    }
    snprintf(text, sizeof(text), "0x%x", unsigned(value));
    return text;
}

template <int I>
void traced(WinApplication* app, x86::CPU& cpu)
{
    if (s_calls[I] >= Limit)
        return s_original[I](app, cpu);
    ++s_calls[I];
    const x86::reg32 esp = cpu.esp, from = app->getMemory<x86::reg32>(esp);
    std::string arguments;
    for (int i = 1; i <= 5; ++i)
        arguments += (i > 1 ? ", " : "") + argument(app->getMemory<x86::reg32>(esp + 4 * i));
    s_original[I](app, cpu);
    const int count = int(cpu.esp - esp) / 4 - 1;   // stdcall: the callee removed its arguments
    size_t end = 0;
    for (int i = 0; i < count && end != std::string::npos; ++i)
        end = arguments.find(", ", end ? end + 1 : 0);
    pf::logInfo("trace: %s(%s) = 0x%x (from 0x%08x)", s_name[I], arguments.substr(0, count > 0 ? end : 0).c_str(),
                unsigned(cpu.eax), unsigned(from));
}

uint32_t s_spent[Slots], s_last = 0;        // microseconds; since when the state has lasted
x86::reg32 s_state = 0;

void report(x86::reg32 state)
{
    const uint32_t now = sceKernelGetProcessTimeLow();
    uint32_t sum = 0;
    for (uint32_t t : s_spent)
        sum += t;
    pf::logInfo("times: state %x took %u ms, %u ms of it in these functions", unsigned(s_state), unsigned(now - s_last) / 1000, unsigned(sum) / 1000);
    for (int n = 0; n < 12; ++n)
    {
        const int most = int(std::max_element(s_spent, s_spent + Slots) - s_spent);
        if (s_spent[most] < 2000)
            break;
        pf::logInfo("times:   %s: %u ms, %d calls", s_name[most], unsigned(s_spent[most]) / 1000, s_calls[most]);
        s_spent[most] = 0;
    }
    memset(s_spent, 0, sizeof(s_spent));
    memset(s_calls, 0, sizeof(s_calls));
    s_state = state;
    s_last = now;
}

template <int I>
void timed(WinApplication* app, x86::CPU& cpu)
{
    const x86::reg32 state = app->getMemory<x86::reg32>(0x4db274);
    if (state != s_state)
        report(state);
    const uint32_t start = sceKernelGetProcessTimeLow();
    s_original[I](app, cpu);
    s_spent[I] += sceKernelGetProcessTimeLow() - start;
    ++s_calls[I];
}

template <int... I>
MethodPtr tracer(int index, bool times, std::integer_sequence<int, I...>)
{
    static const MethodPtr s_tracers[] = { &traced<I>... }, s_timers[] = { &timed<I>... };
    return times ? s_timers[index] : s_tracers[index];
}
}

void traceCalls(WinApplication& app)
{
    static const char* const s_noise[] = { "CriticalSection", "Interlocked", "Tls", "GetLastError", "SetLastError", "Heap",
                                           "GetCurrentThreadId", "timeGetTime", "GetTickCount", "QueryPerformance" };
    const std::string measured = pf::Config::getString("call_times", "");
    const std::string bases = measured.empty() ? pf::Config::getString("call_trace", "") : measured;
    int slot = 0;
    for (const char* at = bases.c_str(); *at; at += strcspn(at, ","), at += *at == ',')
    {
        const x86::reg32 base = x86::reg32(strtoul(at, nullptr, 16));
        for (x86::reg32 a = base == 0x400000 ? base : base + 0xa00; a < base + 0x1000 && slot < Slots; ++a)     // with COM
        {
            const char* name = app.getMethodName(a);
            bool skip = !name;
            for (const char* noise : s_noise)
                skip = skip || (measured.empty() && strstr(name, noise));
            if (skip)
                continue;
            s_name[slot] = name;
            s_original[slot] = app.replaceMethod(a, tracer(slot, !measured.empty(), std::make_integer_sequence<int, Slots>()));
            ++slot;
        }
    }
    if (slot)
        pf::logInfo("trace: %d functions", slot);
}

}
