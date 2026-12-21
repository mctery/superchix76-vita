// A watch for the log. When the game has shown no picture for 3 seconds of a race (states 0xd to 0x16), it writes what the game's
// thread and the helper are doing, the work they share and the values of the player's car, once for each stop. A hang on the Vita
// on 21 Dec 2026, after a crash in a race, left no trace: the picture stood still, the sound went on (docs/4-on-the-vita.md).
// It counts checks, not time, so while the process is suspended (the PS button) nothing adds up.
#include "did3d.h"

#include <lib/memmap.h>
#include <platform/cores.h>
#include <platform/log.h>
#include <platform/sync.h>
#include <psp2/kernel/threadmgr.h>
#include <cstring>

namespace port
{
namespace watchdog
{
namespace
{

const uint32_t GameState = 0x4db274, Cars = 0x4dd124;          // the state of the game; the eight cars, the player's first
const uint32_t Velocity = 0x1090, Spin = 0x15e8, Matrix = 0x46e0; // in a car
const unsigned CheckMs = 250, StillChecks = 12;                // 3 seconds without a picture
int s_game = -1;

uint32_t word(uint32_t address)
{
    uint32_t value;
    memcpy(&value, win32::g_guestBase + address, 4);
    return value;
}

double number(uint32_t address)
{
    float value;
    memcpy(&value, win32::g_guestBase + address, 4);
    return value;
}

// The name of what a thread waits for, if it is a semaphore, a mutex or an event flag.
void nameOf(SceUID id, char (&name)[32])
{
    SceKernelSemaInfo sema;
    SceKernelMutexInfo mutex;
    SceKernelEventFlagInfo flag;
    memset(&sema, 0, sizeof(sema));
    memset(&mutex, 0, sizeof(mutex));
    memset(&flag, 0, sizeof(flag));
    sema.size = sizeof(sema);
    mutex.size = sizeof(mutex);
    flag.size = sizeof(flag);
    strcpy(name, "-");
    if (id <= 0)
        return;
    if (sceKernelGetSemaInfo(id, &sema) >= 0)
        memcpy(name, sema.name, sizeof(name));
    else if (sceKernelGetMutexInfo(id, &mutex) >= 0)
        memcpy(name, mutex.name, sizeof(name));
    else if (sceKernelGetEventFlagInfo(id, &flag) >= 0)
        memcpy(name, flag.name, sizeof(name));
    name[31] = 0;
}

// Its state, what it waits for, and how much of 100 ms it ran: all of it means a loop, none of it a wait that does not end.
void describe(const char* who, int thread)
{
    if (thread < 0)
        return;
    SceKernelThreadInfo before, after;
    memset(&before, 0, sizeof(before));
    memset(&after, 0, sizeof(after));
    before.size = after.size = sizeof(SceKernelThreadInfo);
    if (sceKernelGetThreadInfo(thread, &before) < 0)
        return;
    sceKernelDelayThread(100 * 1000);
    if (sceKernelGetThreadInfo(thread, &after) < 0)
        return;
    char name[32];
    nameOf(after.waitId, name);
    pf::logInfo("watchdog: %s thread: status 0x%x, waits (type 0x%x) for 0x%x \"%s\", priority %d, core %d, ran %u us of 100 ms",
                who, unsigned(after.status), unsigned(after.waitType), unsigned(after.waitId), name, int(after.currentPriority),
                int(after.currentCpuId), unsigned(after.runClocks - before.runClocks));
}

void describeCar()
{
    const uint32_t car = word(Cars);
    if (!win32::MemMap::isGuestRange(car, Matrix + 4))
        return;
    pf::logInfo("watchdog: player's car %08x: velocity %g %g %g, spin %g %g %g", unsigned(car), number(car + Velocity),
                number(car + Velocity + 4), number(car + Velocity + 8), number(car + Spin), number(car + Spin + 4),
                number(car + Spin + 8));
    const uint32_t m = word(car + Matrix);
    if (win32::MemMap::isGuestRange(m, 48))
        pf::logInfo("watchdog: its matrix %g %g %g / %g %g %g / %g %g %g, at %g %g %g", number(m), number(m + 4), number(m + 8),
                    number(m + 12), number(m + 16), number(m + 20), number(m + 24), number(m + 28), number(m + 32), number(m + 36),
                    number(m + 40), number(m + 44));
}

int entry(void*)
{
    uint32_t last = did3d::picturesSoFar(), still = 0;
    for (;;)
    {
        sceKernelDelayThread(CheckMs * 1000);
        const uint32_t pictures = did3d::picturesSoFar(), state = word(GameState);
        if (pictures != last || state < 0xd || state > 0x16)
        {
            last = pictures;
            still = 0;
            continue;
        }
        if (++still != StillChecks)
            continue;
        pf::logInfo("watchdog: no picture for %u ms in state %x, after %u pictures", still * CheckMs, unsigned(state),
                    unsigned(pictures));
        describe("game's", s_game);
        describe("helper's", did3d::helperThread());
        did3d::logShared();
        describeCar();
    }
    return 0;
}

}

void start(int gameThread)
{
    s_game = gameThread;
    // Above the threads it shares its core with, so that one of them in a loop does not stop it; it wakes 4 times a second.
    (new pf::Thread("watchdog", &entry, nullptr, pf::Thread::PriorityHigh, 16 * 1024, pf::cores::mask(pf::cores::Io)))->start();
}

}
}
