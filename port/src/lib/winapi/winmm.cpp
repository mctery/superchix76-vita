#include <winapi/winmm.h>
#include <winapi/support.h>
#include <lib/timer.h>
#include <platform/log.h>
#include <x86.h>

namespace win32 { namespace winmm
{

UINT joyGetNumDevs(WinApplication* app, x86::CPU& cpu)
{
    RC_USE(app);
    RC_USE(cpu);
    return 0;
}

BOOL PlaySoundA(WinApplication* app, x86::CPU& cpu,
                x86::reg32 pszSound, HANDLE hmod, DWORD fdwSound)
{
    RC_USE(app);
    RC_USE(cpu);
    RC_USE(pszSound);
    RC_USE(hmod);
    RC_USE(fdwSound);
    return 1;
}

static const MMRESULT TIMERR_NOERROR = 0;
static const MMRESULT TIMERR_NOCANDO = 97;
static const UINT PeriodMin = 1;
static const UINT PeriodMax = 1000000;

MMRESULT timeBeginPeriod(WinApplication* app, x86::CPU& cpu,
                         UINT uPeriod)
{
    RC_USE(app);
    RC_USE(cpu);
    return uPeriod >= PeriodMin && uPeriod <= PeriodMax ? TIMERR_NOERROR : TIMERR_NOCANDO;
}

MMRESULT timeEndPeriod(WinApplication* app, x86::CPU& cpu,
                       UINT uPeriod)
{
    RC_USE(app);
    RC_USE(cpu);
    return uPeriod >= PeriodMin && uPeriod <= PeriodMax ? TIMERR_NOERROR : TIMERR_NOCANDO;
}

MMRESULT timeGetDevCaps(WinApplication* app, x86::CPU& cpu,
                        LPTIMECAPS ptc, UINT cbtc)
{
    RC_USE(app);
    RC_USE(cpu);
    if (!ptc || cbtc != sizeof(*ptc))
        return TIMERR_NOCANDO;
    ptc->wPeriodMin = PeriodMin;
    ptc->wPeriodMax = PeriodMax;
    return TIMERR_NOERROR;
}

DWORD timeGetTime(WinApplication* app, x86::CPU& cpu)
{
    RC_USE(app);
    RC_USE(cpu);
    return timeGetTickCount();
}

MMRESULT timeKillEvent(WinApplication* app, x86::CPU& cpu,
                       UINT uTimerID)
{
    RC_USE(app);
    RC_USE(cpu);
    return win32::Timer::kill(uTimerID) ? TIMERR_NOERROR : TIMERR_NOCANDO;
}

MMRESULT timeSetEvent(WinApplication* app, x86::CPU& cpu,
                      UINT uDelay, UINT uResolution, LPTIMECALLBACK lpTimeProc,
                      x86::reg32 dwUser, UINT fuEvent)
{
    RC_USE(uResolution);
    if (fuEvent & ~0x101u)
        unsupported(app, cpu, "timeSetEvent", "flags 0x%x", fuEvent);
    if (cpu.terminate || !lpTimeProc || uDelay < PeriodMin || uDelay > PeriodMax)
        return 0;
    return win32::Timer::set(app, uDelay, lpTimeProc, dwUser, (fuEvent & 1) != 0);
}

}}
