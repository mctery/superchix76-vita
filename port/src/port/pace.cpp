// The display of the Vita changes 59.94 times a second, and the port makes a picture for every period. This looks smooth when the
// pictures keep exactly to it, and when each shows the game as it is at the time it appears. So
//   - a picture begins one period after the one before, and the pad is read then,
//   - it appears at a vertical blank that is fixed from its begin on, two and a half periods later (the display waits for it:
//     gxm_device.cpp),
//   - the game's clock goes on by the time between the appearance of two pictures (0x470040).
//
// The two and a half periods are room for a picture that takes longer than one, and for the GPU, which needs 7 to 10 ms after the
// game. Only when the game has fallen behind by more than Late does the rhythm move on, by whole periods: one picture stays
// longer, and the game's clock takes it into account. A picture that still misses its vertical blank appears one later, and so do
// the ones after it until the rhythm moves on, because each waits for the vertical blank of the one before. They follow each
// other one period apart, but 17 ms later. The log counts these as late, and the pictures that stayed on the display longer than
// planned as repeated (gxm_device.cpp). With two periods the first test build was late for most of a race on the Vita.
//
// When the pictures have been late for CatchUpAfter in a row, while the game itself is in time, the game leaves out one begin. The
// pictures on their way fill the gap, so nothing can be seen of it, and from then on they appear at their time again. The game's
// clock does not count the periods that the display catches up, here or when the rhythm moves on: it goes on by the time between
// the appearance of two pictures. The log counts this as caught up. Test build 2 stayed late for the last 15 s of a race after the
// GPU had needed 18 ms for a few pictures.
//
// Three display buffers are enough: the GPU draws a picture into the buffer of the one three before, which has left the display
// half a period after the begin.
//
// rhythm=40 in sc76.cfg (tests only) makes a picture every one and a half periods, as version 0.2 did: they stay for one and for
// two periods in turn, and there are three periods between the begin of a picture and its appearance.
#include "guestcode.h"
#include "pace.h"
#include "record.h"

#include <platform/config.h>
#include <platform/gxm.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/time.h>
#include <psp2/display.h>

#include <algorithm>
#include <cmath>

namespace port { namespace pace {

namespace
{

// Times are counted in half periods: twice the number of a vertical blank, and 1 more for the middle between it and the next.
const float HalfUs = 1000000.0f / 59.94f / 2.0f;
uint32_t Length = 2, Ahead = 5;                     // 3 and 6 with rhythm=40
const float Late = 10000.0f, Pause = 100000.0f;     // microseconds; after a pause the rhythm begins anew
const uint32_t CatchUpAfter = 30;                   // pictures

bool        s_running;
uint32_t    s_begin;                                // of the picture that is being made
uint32_t    s_before;                               // the vertical blank at which the one before appears
uint32_t    s_seen, s_seenUs;                       // a vertical blank and when it was
uint32_t    s_picture, s_steppedPicture = ~0u;      // numbers of pictures: the one being made, the last one the clock went on for
float       s_rest;                                 // of the clock, below a millisecond
uint32_t    s_unseen;                               // half periods the display caught up by: the clock leaves them out
uint32_t    s_quietUntil;                           // no catching up before this picture: the ones on their way are still late

uint32_t    s_startUs, s_pictures, s_sumUs, s_longestUs, s_delayed, s_caughtUp;         // for the report
uint32_t    s_first;                                // the first picture of the rhythm
uint32_t    s_used[4], s_told;                      // with timing_log: the game's time for the last pictures, lines in the log so far

// timing_log: when the rhythm gave way (how far the game was behind) or caught up (after how many late pictures), how long after
// its start, in which state of the game, and what the game's last pictures took. At most 60 lines, so that a race with many does
// not fill the log.
void tell(const char* what, float amount, const char* unit)
{
    if (!pf::perf::enabled() || s_told >= 60)
        return;
    ++s_told;
    const uint32_t* u = s_used;
    const uint32_t i = s_picture;
    pf::logInfo("pace: %s at picture %u of the rhythm (state %x), %.1f %s; the game took %.1f %.1f %.1f %.1f ms for the last four",
                what, unsigned(i - s_first), unsigned(sc76::native::word(0x4db274)), double(amount), unit, u[(i + 0) % 4] / 1000.0,
                u[(i + 1) % 4] / 1000.0, u[(i + 2) % 4] / 1000.0, u[(i + 3) % 4] / 1000.0);
}

float microsecondsUntil(uint32_t time)
{
    uint32_t number = 0, us = 0;
    if (pf::gxm::Device::get().lastVblank(&number, &us) && int32_t(number - s_seen) > 0)
        s_seen = number, s_seenUs = us;
    return float(int32_t(time - 2 * s_seen)) * HalfUs - float(int32_t(pf::perf::now() - s_seenUs));
}

}

uint32_t showAt()
{
    if (port::recording())
        return 0;
    if (!s_running)
    {
        static const bool forty = pf::Config::getInt("rhythm", 60) == 40;
        if (forty)
            Length = 3, Ahead = 6;
        s_running = true;
        sceDisplayWaitVblankStart();
        s_seen = sceDisplayGetVcount();
        s_seenUs = pf::perf::now();
        s_begin = 2 * (s_seen + 2) - Ahead;         // it is complete already: the vertical blank after the next
        s_before = 0;
        s_quietUntil = s_picture + 4;
        s_first = s_picture;
    }
    return (s_begin + Ahead) / 2;
}

void wait()
{
    const uint32_t used = pf::perf::now() - s_startUs;
    s_sumUs += used;
    s_longestUs = std::max(s_longestUs, used);
    s_used[s_picture % 4] = used;
    ++s_pictures;
    ++s_picture;
    if (port::recording())
        port::recordTime(used);
    if (s_running)
    {
        s_before = showAt();
        s_begin += Length;
        float left = microsecondsUntil(s_begin);
        uint32_t run = 0, extra = 0;
        const uint32_t lateBy = pf::gxm::Device::get().lateness(&run);
        if (left < -Pause)
            stop();
        else if (left < -Late)
        {
            extra = uint32_t(std::ceil((-left - Late) / (2.0f * HalfUs)));
            ++s_delayed;
            tell("gave way", -left / 1000.0f, "ms behind");
        }
        else if (left > 0.0f && lateBy && run >= CatchUpAfter && int32_t(s_picture - s_quietUntil) >= 0)
        {
            extra = lateBy;
            ++s_caughtUp;
            tell("caught up", float(run), "late pictures before");
        }
        if (extra)
        {
            s_begin += 2 * extra;
            s_unseen += 2 * std::min(extra, lateBy);
            s_quietUntil = s_picture + 4;
            if (left >= -Late)
                left = microsecondsUntil(s_begin);
        }
        if (s_running && left > 0.0f)
            pf::sleepUs(uint32_t(left));
    }
    s_startUs = pf::perf::now();
}

void waited(uint32_t us) { s_startUs += us; }

void stop()
{
    s_running = false;
    s_before = 0;
    s_unseen = 0;
}

Report report()
{
    const Report r = { s_pictures, s_pictures ? s_sumUs / s_pictures : 0, s_longestUs, s_delayed, s_caughtUp };
    s_pictures = s_sumUs = s_longestUs = s_delayed = s_caughtUp = 0;
    return r;
}

// Milliseconds the game's clock goes on by for the picture it is about to make.
static uint32_t step(bool racing)
{
    const uint32_t LongUs = 600000;
    static uint32_t s_lastUs = 0;
    const uint32_t now = pf::perf::now(), since = now - s_lastUs;
    s_lastUs = now;
    if (s_steppedPicture == s_picture)
        return 10;                                  // once more for the same picture; less than this the game does not know
    s_steppedPicture = s_picture;
    // While something is loaded the clock goes on as the game's own does: for the cars, so long a step is none at all. In a race
    // only the home screen can have taken so long, and that is nobody's lap time.
    if (!s_running && since >= LongUs && !racing)
        return since / 1000;
    uint32_t periods = s_running && s_before ? 2 * (showAt() - s_before) : Length;
    periods -= std::min(s_unseen, periods - std::min(periods, Length));
    s_unseen = 0;
    s_rest += float(periods) * HalfUs;
    const uint32_t ms = uint32_t(s_rest / 1000.0f);
    s_rest -= float(ms) * 1000.0f;
    return ms;
}

}}

namespace sc76
{

void sub_470040_guest(App* app, CPU& cpu);

namespace native
{

// 0x470040: the game's clock goes on. The game measures the time since the last call and evens it out over 20 calls. The times of
// the display are even already.
void sub_470040(App* app, CPU& cpu)
{
    const reg32 Clock = 0x4f1a68, Offset = 0x4f1a70, Stopped = 0x4f1a78, Before = 0x4f1a7c, Behind = 0x4f1a94, Watcher = 0x4f1aa0, Fixed = 0x4f1aa8;
    const reg32 GameState = 0x4db274, Racing = 0xf;
    if (port::recording() || word(Fixed))
        return sub_470040_guest(app, cpu);
    const reg32 ms = port::pace::step(word(GameState) == Racing);
    *at<reg32>(Before) = word(Clock);
    *at<reg32>(word(Stopped) ? Offset : Clock) += ms;
    *at<reg32>(Behind) = 0;
    if (word(Watcher))
        callAddress(app, cpu, word(Watcher), { 1 });
    ret(cpu);
}

}

}
