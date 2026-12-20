// The music of the user's CD: a player that streams the audio tracks of the disc image into the mixer, and the Windows
// "cdaudio" device (MCI) the game drives it with.
#include <lib/audio.h>
#include <lib/winapp.h>
#include <platform/cores.h>
#include <platform/log.h>
#include <platform/sync.h>
#include <winapi/dsound/idirectsound.h>
#include <winapi/extra.h>
#include <winapi/support.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

namespace win32 { namespace winmm
{
#define SC_ARGS WinApplication* app, x86::CPU& cpu

namespace
{
const uint32_t FramesPerSector = 588, Rate = 44100, SectorBytes = 2352;
const uint32_t RingSectors = 150, ReadSectors = 15;     // 2 s buffered, read 0.2 s at a time

class Player
{
public:
    Player() : m_mutex("cd player", false), m_wake("cd player", 0), m_ring(RingSectors * FramesPerSector * 2),
               m_thread("cd player", &entry, this, pf::Thread::PriorityNormal, 32 * 1024, pf::cores::mask(pf::cores::Io))
    {
        m_thread.start();
    }

    // Plays sectors from..to; both from the start of the image.
    void play(uint32_t from, uint32_t to)
    {
        pf::LockGuard guard(m_mutex);
        if (from != m_position || !m_filled)
            place(from);
        m_end = to;
        m_playing = from < to;
        wake();
    }
    void stop() { pf::LockGuard guard(m_mutex); m_playing = false; }
    void seek(uint32_t sector)
    {
        pf::LockGuard guard(m_mutex);
        m_playing = false;
        place(sector);
    }
    bool playing() { pf::LockGuard guard(m_mutex); return m_playing; }
    uint32_t position() { pf::LockGuard guard(m_mutex); return m_position; }

    // Audio thread: adds the next frames, resampled when the port does not run at the rate of a CD.
    static void mix(x86::sreg32* out, x86::reg32 frames, x86::reg32 rate);

private:
    void wake()                     // with the mutex held: the reader has something to do
    {
        if (!m_woken)
            m_wake.post();
        m_woken = true;
    }

    void place(uint32_t sector)     // with the mutex held
    {
        m_position = m_read = sector;
        m_first = m_filled = m_frame = m_phase = 0;
        ++m_generation;
    }

    static int entry(void* self) { static_cast<Player*>(self)->run(); return 0; }

    void run()
    {
        FILE* file = fopen(disc::imagePath().c_str(), "rb");
        if (file)
            setvbuf(file, nullptr, _IONBF, 0);
        std::vector<int16_t> block(ReadSectors * FramesPerSector * 2);
        while (true)
        {
            uint32_t sector, count, generation;
            {
                pf::LockGuard guard(m_mutex);
                m_woken = false;
                const bool room = RingSectors - m_filled >= ReadSectors;
                count = m_playing && room ? std::min(ReadSectors, m_end - std::min(m_read, m_end)) : 0;
                sector = m_read;
                generation = m_generation;
            }
            if (!count)
            {
                m_wake.waitFor(100);
                continue;
            }
            const bool ok = file && fseek(file, long(sector) * SectorBytes, SEEK_SET) == 0
                            && fread(block.data(), SectorBytes, count, file) == count;
            pf::LockGuard guard(m_mutex);
            if (generation != m_generation)
                continue;
            if (!ok)
            {
                pf::logError("cd: sector %u of the image cannot be read", unsigned(sector));
                m_playing = false;
                continue;
            }
            for (uint32_t i = 0; i < count; ++i)
                memcpy(&m_ring[((m_first + m_filled + i) % RingSectors) * FramesPerSector * 2], &block[i * FramesPerSector * 2],
                       SectorBytes);
            m_filled += count;
            m_read += count;
        }
    }

    pf::Mutex               m_mutex;
    pf::Semaphore           m_wake;
    std::vector<int16_t>    m_ring;
    uint32_t                m_first = 0, m_filled = 0;      // sectors in the ring
    uint32_t                m_position = 0, m_frame = 0;    // sector being played and frame in it
    uint32_t                m_phase = 0;
    uint32_t                m_read = 0, m_end = 0;          // next sector to read, end of the playback
    uint32_t                m_generation = 0;
    bool                    m_playing = false, m_woken = false;
    pf::Thread              m_thread;
};

Player* s_player = nullptr;

void Player::mix(x86::sreg32* out, x86::reg32 frames, x86::reg32 rate)
{
    Player& p = *s_player;
    pf::LockGuard guard(p.m_mutex);
    const uint32_t step = uint32_t((uint64_t(Rate) << 16) / rate);
    for (; p.m_playing && frames; --frames, out += 2)
    {
        if (p.m_position >= p.m_end)
        {
            p.m_playing = false;
            break;
        }
        if (!p.m_filled)
            break;      // the reader is behind: silence
        const int16_t* sample = &p.m_ring[(p.m_first * FramesPerSector + p.m_frame) * 2];
        out[0] += sample[0];
        out[1] += sample[1];
        p.m_phase += step;
        p.m_frame += p.m_phase >> 16;
        p.m_phase &= 0xffff;
        if (p.m_frame >= FramesPerSector)
        {
            p.m_frame -= FramesPerSector;
            p.m_first = (p.m_first + 1) % RingSectors;
            --p.m_filled;
            ++p.m_position;
        }
    }
    if (p.m_playing && p.m_filled < RingSectors - ReadSectors)
        p.wake();
}

enum TimeFormat { Milliseconds = 0, Msf = 2, Tmsf = 10 };
TimeFormat s_format = Msf;
const DWORD DeviceId = 1;

uint32_t trackOf(uint32_t sector)
{
    const std::vector<disc::Track>& tracks = disc::tracks();
    uint32_t i = 0;
    while (i + 1 < tracks.size() && sector >= tracks[i + 1].start)
        ++i;
    return i;
}

DWORD packMsf(uint32_t sectors) { return sectors / 75 / 60 | sectors / 75 % 60 << 8 | sectors % 75 << 16; }

DWORD fromSector(uint32_t sector)
{
    if (s_format == Milliseconds)
        return DWORD(uint64_t(sector) * 1000 / 75);
    if (s_format == Msf)
        return packMsf(sector);
    const uint32_t track = trackOf(sector);
    return (track + 1) | packMsf(sector - disc::tracks()[track].start) << 8;
}

bool toSector(DWORD value, uint32_t* sector)
{
    const std::vector<disc::Track>& tracks = disc::tracks();
    if (s_format == Milliseconds)
        *sector = uint32_t((uint64_t(value) * 75 + 999) / 1000);
    else
    {
        uint32_t start = 0;
        if (s_format == Tmsf)
        {
            const uint32_t track = value & 0xff;
            if (!track || track > tracks.size())
                return false;
            start = tracks[track - 1].start;
            value >>= 8;
        }
        *sector = start + ((value & 0xff) * 60 + (value >> 8 & 0xff)) * 75 + (value >> 16 & 0xff);
    }
    return *sector <= tracks.back().start + tracks.back().length;
}

DWORD openDevice(WinApplication* app)
{
    if (!disc::present())
        return 262;                     // MCIERR_HARDWARE
    if (!s_player)
    {
        s_player = new Player;          // for the life of the process
        dsound::sharedDevice(app)->setSource(&Player::mix);
    }
    return 0;
}
}

// Messages and structures of MCI (mmsystem.h). Each parameter block starts with the window to notify.
DWORD mciSendCommandA(SC_ARGS, DWORD device, UINT message, DWORD flags, GuestPtr parameters)
{
    RC_USE(cpu);
    enum { Open = 0x803, Close = 0x804, Play = 0x806, Seek = 0x807, Stop = 0x808, Pause = 0x809, Set = 0x80d, Status = 0x814,
           Resume = 0x855, From = 4, To = 8, Track = 0x10, Item = 0x100, SeekToStart = 0x100, SeekToEnd = 0x200 };
    enum { InvalidDevice = 257, Unrecognized = 261, Hardware = 262, OutOfRange = 282, BadTimeFormat = 293 };
    x86::reg32* p = parameters ? &app->getMemory<x86::reg32>(parameters) : nullptr;
    if (message == Open)
    {
        const DWORD result = openDevice(app);
        if (!result)
            p[1] = DeviceId;
        pf::logInfo("cd: device opened: %u", unsigned(result));
        return result;
    }
    if (device != DeviceId || !s_player)
        return InvalidDevice;
    const std::vector<disc::Track>& tracks = disc::tracks();
    const uint32_t end = tracks.back().start + tracks.back().length;
    switch (message)
    {
    case Play:
    {
        uint32_t from = s_player->position(), to = end;
        if ((flags & From && !toSector(p[1], &from)) || (flags & To && !toSector(p[2], &to)))
            return OutOfRange;
        pf::logInfo("cd: play track %u, sectors %u to %u", unsigned(trackOf(from) + 1), unsigned(from), unsigned(to));
        if (!tracks[trackOf(from)].audio)
            return Hardware;
        s_player->play(from, to);
        return 0;
    }
    case Stop:
    case Pause:
    case Close:
        s_player->stop();
        return 0;
    case Resume:
        s_player->play(s_player->position(), end);
        return 0;
    case Seek:
    {
        uint32_t sector = flags & SeekToEnd ? end : 0;
        if (flags & To && !toSector(p[1], &sector))
            return OutOfRange;
        s_player->seek(sector);
        return 0;
    }
    case Set:       // the door, or the time format
        if (flags & 0x400)
        {
            if (p[1] != Milliseconds && p[1] != Msf && p[1] != Tmsf)
                return BadTimeFormat;
            s_format = TimeFormat(x86::reg32(p[1]));
        }
        return 0;
    case Status:
    {
        const uint32_t track = flags & Track ? x86::reg32(p[3]) : 0;
        if (!(flags & Item) || (flags & Track && (!track || track > tracks.size())))
            return OutOfRange;
        switch (x86::reg32(p[2]))
        {
        case 1:                         // length
        {
            const uint32_t length = track ? tracks[track - 1].length : end;
            p[1] = s_format == Milliseconds ? DWORD(uint64_t(length) * 1000 / 75) : packMsf(length);
            return 0;
        }
        case 2: p[1] = fromSector(track ? tracks[track - 1].start : s_player->position()); return 0;
        case 3: p[1] = DWORD(tracks.size()); return 0;
        case 4: p[1] = s_player->playing() ? 0x20e : 0x20d; return 0;       // playing, or stopped (also when paused)
        case 5: case 7: p[1] = 1; return 0;                                  // a disc is in, ready
        case 6: p[1] = s_format; return 0;
        case 8: p[1] = trackOf(s_player->position()) + 1; return 0;
        case 0x4001: p[1] = tracks[(track ? track : 1) - 1].audio ? 0x440 : 0x441; return 0;
        default: break;
        }
        pf::logInfo("cd: status item 0x%x is not known", unsigned(x86::reg32(p[2])));
        return Unrecognized;
    }
    default:
        pf::logInfo("cd: message 0x%x flags 0x%x is not known", message, unsigned(flags));
        return Unrecognized;
    }
}

DWORD mciSendStringA(SC_ARGS, LPCSTR command, LPSTR result, UINT size, HWND)
{
    if (result && size)
        result[0] = 0;
    if (!strcasecmp(command, "set cdaudio time format tmsf"))
        s_format = Tmsf;
    else if (!strncasecmp(command, "set cdaudio time format millisec", 32) || !strcasecmp(command, "set cdaudio time format ms"))
        s_format = Milliseconds;
    else if (!strcasecmp(command, "set cdaudio time format msf"))
        s_format = Msf;
    else if (!strcasecmp(command, "stop cdaudio") || !strcasecmp(command, "close cdaudio"))
    {
        if (s_player)
            s_player->stop();
    }
    else
    {
        pf::logInfo("cd: command \"%s\" is not known (from 0x%08x)", command, callerAddress(app, cpu));
        return 261;
    }
    return 0;
}

BOOL mciGetErrorStringA(SC_ARGS, DWORD error, LPSTR text, UINT size)
{
    RC_USE(app);
    RC_USE(cpu);
    return snprintf(text, size, "CD audio error %u", unsigned(error)) > 0;
}

}}
