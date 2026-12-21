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

const float HalfUs = 1000000.0f / 59.94f / 2.0f;
uint32_t Length = 2, Ahead = 5;
const float Late = 10000.0f, Pause = 100000.0f;
const uint32_t CatchUpAfter = 30;

bool        s_running;
uint32_t    s_begin;
uint32_t    s_before;
uint32_t    s_seen, s_seenUs;
uint32_t    s_picture, s_steppedPicture = ~0u;
float       s_rest;
uint32_t    s_unseen;
uint32_t    s_quietUntil;

uint32_t    s_startUs, s_pictures, s_sumUs, s_longestUs, s_delayed, s_caughtUp;
uint32_t    s_first;
uint32_t    s_used[4], s_told;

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
        s_begin = 2 * (s_seen + 2) - Ahead;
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

static uint32_t step(bool racing)
{
    const uint32_t LongUs = 600000;
    static uint32_t s_lastUs = 0;
    const uint32_t now = pf::perf::now(), since = now - s_lastUs;
    s_lastUs = now;
    if (s_steppedPicture == s_picture)
        return 10;
    s_steppedPicture = s_picture;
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
