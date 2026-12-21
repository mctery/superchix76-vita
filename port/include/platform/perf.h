#ifndef PLATFORM_PERF_H_
#define PLATFORM_PERF_H_

#include <cstdint>

namespace pf { namespace perf {

enum Counter
{
    SlotWait,
    FenceWait,
    GilWait,
    Render,
    QueueWait,
    GpuLatency,
    FlipWait,
    Preempted,
    CounterCount
};

enum Block
{
    BlockOther,
    BlockSleep,
    BlockWait,
    BlockCritSec,
    BlockFile,
    BlockSwap,
    BlockPreempt,
    BlockCount
};

enum Holder
{
    HolderGame,
    HolderTimer,
    HolderIo,
    HolderHelper,
    HolderMain,
    HolderCount
};

enum Upload
{
    UploadLevels,
    UploadBytes,
    UploadAsync,
    UploadWorkerUs,
    UploadReadBacks,
    UploadReadBackBytes,
    UploadReadBackUs,
    UploadCacheHits,
    UploadEvictions,
    UploadRenderWaits,
    UploadRenderWaitUs,
    UploadGameWaits,
    UploadGameWaitUs,
    UploadGuestBlocks,
    UploadGuestBlockUs,
    UploadCount
};

enum Alloc : int
{
    AllocOther,
    AllocVirtual,
    AllocHeapLarge,
    AllocHeapChunk,
    AllocFileView,
    AllocTextureLock,
    AllocBuffer,
    AllocThread,
    AllocSound,
    AllocCount
};

const char* allocName(Alloc kind);

enum Audio
{
    AudioRendersUnlocked,
    AudioRenderUnlockedUs,
    AudioRendersLocked,
    AudioRenderLockedUs,
    AudioLoopsUnlocked,
    AudioLoopUnlockedUs,
    AudioLoopMaxUs,
    AudioTicksLocked,
    AudioCallbacksLocked,
    AudioNotificationsLocked,
    AudioLibraryLocked,
    AudioBankRuns,
    AudioBankUs,
    AudioBankInstructions,
    AudioBankDecodes,
    AudioBankNative,
    AudioBankInterpreted,
    AudioOutputSamples,
    AudioSaturatedHigh,
    AudioSaturatedLow,
    AudioCount
};

enum Count
{
    CountClock,
    CountCritSec,
    CountCritSecWait,
    CountRelease,
    CountYield,
    CountCount
};

enum Event
{
    EventTextureLocks,
    EventBufferLocks,
    EventFileReads,
    EventFileBytes,
    EventFileUs,
    EventJdlz,
    EventJdlzUs,
    EventTextureCreates,
    EventTextureCreateUs,
    EventSkins,
    EventSkinUs,
    EventDrainWaits,
    EventDrainWaitUs,
    EventQueueRunUs,
    EventSlotWaitUs,
    EventFenceWaitUs,
    EventGpuGrowths,
    EventGpuGrowthKb,
    EventGpuGrowthUs,
    EventCount
};

enum RenderPart
{
    RenderResolve,
    RenderPlan,
    RenderPrograms,
    RenderProgramCreates,
    RenderProgramCreateUs,
    RenderLists,
    RenderListWait,
    RenderListSteals,
    RenderListStealsWon,
    RenderUploadWait,
    RenderScenes,
    RenderSceneCount,
    RenderDrawCount,
    RenderPartCount
};

struct Totals
{
    uint32_t events[EventCount];
    uint32_t uploads[UploadCount];
    uint32_t blocked[BlockCount];
    uint32_t releases;
    uint32_t relockUs;
    uint32_t held[HolderCount];
    uint32_t preempted;
    uint32_t preemptWaits;
    uint32_t preemptWaitUs;
};

const uint32_t HitchUs = 41700;
struct SlowPresent
{
    uint32_t frame;
    uint32_t presentUs;
    uint32_t intervalUs;
    uint32_t renderUs;
    uint32_t queueUs;
    uint32_t renderAvgUs;
    uint32_t queueAvgUs;
    uint32_t parts[RenderPartCount];
    uint32_t partAvgs[RenderPartCount];
};

extern bool g_enabled;
extern bool g_timed;
extern bool g_hitch;
extern bool g_counting;
extern int g_nextBlock;

void eventSlow(Event event, uint32_t value);
inline void event(Event event, uint32_t value)
{
    if (__builtin_expect(g_hitch, 0))
        eventSlow(event, value);
}
inline bool hitch() { return g_hitch; }
inline bool timed() { return g_timed; }
void totals(Totals& out);
void renderPart(RenderPart part, uint32_t value);
inline bool gameHolder(Holder holder) { return holder == HolderGame || holder == HolderMain; }
const SlowPresent* peekSlowPresent();
void popSlowPresent();
uint32_t droppedSlowPresents();

void countSlow(Count counter);
inline void count(Count counter)
{
    if (__builtin_expect(g_counting, 0))
        countSlow(counter);
}
void startCounting();
uint32_t takeCount(Count counter);
uint32_t peekCount(Count counter);

void init(bool enabled, bool hitchLog);
inline bool enabled() { return g_enabled; }
inline void blocking(Block block) { g_nextBlock = block; }
void gameBlocked(Block block, uint32_t microseconds, uint32_t relockUs);
uint32_t gameBlockedTotal();
void trackThread(const char* name);
int holderSlot(const char* name);
void held(Holder holder, int slot, uint32_t microseconds);
void timerFired(uint32_t callback, uint32_t microseconds);
uint32_t now();
void add(Counter counter, uint32_t microseconds);
void preemptWait(uint32_t microseconds);
void gpuBusy(uint32_t microseconds);
void upload(Upload counter, uint32_t value);
void guestBlock(Alloc kind, uint32_t bytes, uint32_t microseconds, uint32_t searchUs);
void audio(Audio counter, uint32_t value);
void audioMax(Audio counter, uint32_t value);
void audioLocked(const char* reason, uint32_t address);
void uploadCache(uint32_t bytes, uint32_t levels);
void framePresented(uint32_t frame, uint32_t renderUs, uint32_t queueUs, uint32_t drawCalls, uint32_t triangles);
bool frameObserved();
typedef void (*Reporter)(uint32_t intervalUs);
void setReporter(Reporter reporter);
typedef void (*FrameObserver)(uint32_t presentUs);
void setFrameObserver(FrameObserver observer);

}}

#endif
