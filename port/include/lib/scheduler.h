#ifndef LIB_SCHEDULER_H_
#define LIB_SCHEDULER_H_

#include <lib/winapp.h>
#include <platform/cores.h>
#include <platform/perf.h>

namespace win32
{

struct ThreadControl;

namespace scheduler
{

enum Level
{
    LevelNormal,
    LevelAboveNormal,
    LevelHighest,
    LevelTimeCritical,
    LevelCount
};

Level levelOf(int windowsPriority);
int hostPriorityOf(int windowsPriority);

void setThreadRole(x86::reg32 entryPoint, pf::cores::Role role, const char* name = nullptr);
pf::cores::Role threadRole(x86::reg32 entryPoint);
const char* threadName(x86::reg32 entryPoint);
void setStartThunk(x86::reg32 thunk, x86::reg32 entryOffset, x86::reg32 parameterOffset);
x86::reg32 resolveEntry(WinApplication* app, x86::reg32 startAddress, x86::reg32 parameter);
void configureGameThreads();

ThreadControl* currentControl();
Level level(const ThreadControl* control);
pf::perf::Holder holder(const ThreadControl* control);
int holderSlot(ThreadControl* control);
void raiseCurrentLevel(Level level);
void setCurrentPriority(int windowsPriority);
int currentPriority();
int priority(x86::reg32 threadId);

int suspend(x86::reg32 threadId);
int resume(x86::reg32 threadId);
bool anySuspended();
bool mustPark(const ThreadControl* control);
void park(ThreadControl* control, const x86::CPU& cpu);

void setExitCode(x86::reg32 threadId, x86::reg32 code);
bool exitCode(x86::reg32 threadId, x86::reg32* code);

}

}

#endif
