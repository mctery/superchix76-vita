// The display of the Vita changes 59.94 times a second. 40 pictures a second are one for every one and a half periods, so they stay
// for one and for two periods in turn. This looks smooth when the pictures keep exactly to it, and when each shows the game as it
// is at the time it appears. So
//   - a picture begins one and a half periods after the one before, and the pad is read then,
//   - it appears at a vertical blank that is fixed from its begin on (the display waits for it: gxm_device.cpp),
//   - the game's clock goes on by the time between the appearance of two pictures (0x470040).
//
// Now and then a picture takes longer than one and a half periods. There are two and a half to three between its begin and its
// appearance, which is room for that. Only when the game has fallen behind by more than Late does the rhythm move on, by whole
// periods: one picture stays longer, and the game's clock takes it into account.
#include "guestcode.h"
#include "pace.h"
#include "record.h"

#include <platform/gxm.h>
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
const uint32_t Length = 3, Ahead = 6;
const float Late = 7000.0f, Pause = 100000.0f;      // microseconds; after a pause the rhythm begins anew

bool        s_running;
uint32_t    s_begin;                                // of the picture that is being made
uint32_t    s_before;                               // the vertical blank at which the one before appears
uint32_t    s_seen, s_seenUs;                       // a vertical blank and when it was
uint32_t    s_picture, s_steppedPicture = ~0u;      // numbers of pictures: the one being made, the last one the clock went on for
float       s_rest;                                 // of the clock, below a millisecond

uint32_t    s_startUs, s_pictures, s_sumUs, s_longestUs, s_delayed;     // for the report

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
        s_running = true;
        sceDisplayWaitVblankStart();
        s_seen = sceDisplayGetVcount();
        s_seenUs = pf::perf::now();
        s_begin = 2 * (s_seen + 2) - Ahead;         // it is complete already: the vertical blank after the next
        s_before = 0;
    }
    return (s_begin + Ahead) / 2;
}

void wait()
{
    const uint32_t used = pf::perf::now() - s_startUs;
    s_sumUs += used;
    s_longestUs = std::max(s_longestUs, used);
    ++s_pictures;
    ++s_picture;
    if (port::recording())
        port::recordTime(used);
    if (s_running)
    {
        s_before = showAt();
        s_begin += Length;
        const float left = microsecondsUntil(s_begin);
        if (left > 0.0f)
            pf::sleepUs(uint32_t(left));
        else if (left < -Pause)
            stop();
        else if (left < -Late)
        {
            s_begin += 2 * uint32_t(std::ceil((-left - Late) / (2.0f * HalfUs)));
            ++s_delayed;
        }
    }
    s_startUs = pf::perf::now();
}

void waited(uint32_t us) { s_startUs += us; }

void stop()
{
    s_running = false;
    s_before = 0;
}

Report report()
{
    const Report r = { s_pictures, s_pictures ? s_sumUs / s_pictures : 0, s_longestUs, s_delayed };
    s_pictures = s_sumUs = s_longestUs = s_delayed = 0;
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
    const uint32_t periods = s_running && s_before ? 2 * (showAt() - s_before) : Length;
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
