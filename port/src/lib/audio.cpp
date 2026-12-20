#include <lib/audio.h>
#include <lib/event.h>
#include <platform/config.h>
#include <platform/cores.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/time.h>
#include <psp2/audioout.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace win32
{

namespace
{

// Hundredths of a decibel to a Q15 gain; -10000 and below is silence.
x86::sreg32 attenuationToGain(x86::sreg32 hundredthsDb)
{
    if (hundredthsDb <= -10000)
        return 0;
    if (hundredthsDb >= 0)
        return AudioDevice::s_unityGain;
    return x86::sreg32(std::pow(10.0f, float(hundredthsDb) / 2000.0f) * float(AudioDevice::s_unityGain) + 0.5f);
}

inline x86::sreg32 sampleValue(x86::reg8 sample)    { return (x86::sreg32(sample) - 128) * 256; }
inline x86::sreg32 sampleValue(x86::sreg16 sample)  { return sample; }

// Mixes up to `frames` output frames from at most `available` source frames starting at `index` in a
// ring of `ringFrames`, interpolating linearly between source frames. Advances index and phase and
// returns the number of source frames consumed.
template <typename Sample, x86::reg32 Channels>
x86::reg32 mixFrames(const Sample* ring, x86::reg32 ringFrames, x86::reg32& index, x86::reg32 available,
                     x86::reg32& phase, x86::reg32 step, const x86::sreg32 (&gain)[2], const x86::sreg32 (&ramp)[2],
                     x86::sreg32* out, x86::reg32 frames)
{
    // Gains in Q30, so a change of place glides over the block.
    x86::sreg32 gainLeft = gain[0] << 15, gainRight = gain[1] << 15;
    x86::reg32 consumed = 0;
    for (x86::reg32 i = 0; i < frames && consumed < available; ++i, out += AudioDevice::s_channelCount)
    {
        const Sample* current = ring + index * Channels;
        const Sample* next = current;
        if (consumed + 1 < available)
            next = index + 1 == ringFrames ? ring : current + Channels;
        const x86::sreg32 fraction = x86::sreg32(phase >> 1);
        x86::sreg32 left = sampleValue(current[0]);
        left += ((sampleValue(next[0]) - left) * fraction) >> 15;
        x86::sreg32 right = left;
        if constexpr (Channels == 2)
        {
            right = sampleValue(current[1]);
            right += ((sampleValue(next[1]) - right) * fraction) >> 15;
        }
        out[0] += (left * (gainLeft >> 15)) >> 15;
        out[1] += (right * (gainRight >> 15)) >> 15;
        gainLeft += ramp[0];
        gainRight += ramp[1];

        phase += step;
        x86::reg32 advance = phase >> 16;
        phase &= 0xffff;
        if (advance > available - consumed)
        {
            advance = available - consumed;
            phase = 0;
        }
        consumed += advance;
        index += advance;
        while (index >= ringFrames)
            index -= ringFrames;
    }
    return consumed;
}

// Advances index and phase like mixFrames without reading samples.
x86::reg32 skipFrames(x86::reg32 ringFrames, x86::reg32& index, x86::reg32 available,
                      x86::reg32& phase, x86::reg32 step, x86::reg32 frames)
{
    const x86::reg64 end = x86::reg64(phase) + x86::reg64(step) * frames;
    x86::reg32 consumed = x86::reg32(end >> 16);
    phase = x86::reg32(end & 0xffff);
    if (consumed >= available)
    {
        consumed = available;
        phase = 0;
    }
    index = (index + consumed) % ringFrames;
    return consumed;
}

// A PC adds the music of the CD after the sound card has turned the game's sounds into an electrical signal, so together
// they can be louder than either may be alone. Here the sum is digital: it is turned down by s_headroom, and what is still
// above s_knee of full scale is bent smoothly towards full scale instead of being cut off.
const float s_headroom = 0.6f, s_knee = 0.6f;

x86::sreg16 limited(x86::sreg32 sample)
{
    const float v = float(sample) * (s_headroom / 32768.0f), size = v < 0.0f ? -v : v;
    if (size <= s_knee)
        return x86::sreg16(v * 32767.0f);
    const float over = (size - s_knee) / (1.0f - s_knee);
    const float bent = s_knee + (1.0f - s_knee) * over / (1.0f + over);
    return x86::sreg16((v < 0.0f ? -bent : bent) * 32767.0f);
}

// A volume in percent (0 to 100) as a Q15 gain.
x86::sreg32 volumeSetting(const char* key)
{
    return (1 << 15) * std::min(std::max(pf::Config::getInt(key, 100), 0), 100) / 100;
}

// Rates SceAudioOut accepts on a BGM port.
const x86::reg32 s_portRates[] = { 8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000 };
const x86::reg32 s_fallbackRate = 48000;
// Output block length.
const x86::reg32 s_blockMs = 20;

}

AudioDevice::AudioDevice()
    :   m_port(-1)
    ,   m_mutex("audio", false)
    ,   m_rate(0)
    ,   m_grain(0)
    ,   m_requestedRate(s_defaultRate)
    ,   m_running(false)
    ,   m_thread(nullptr)
{
    m_masterGain[0] = s_unityGain;
    m_masterGain[1] = s_unityGain;
    if (!configurePort(portRate(s_defaultRate)))
        return;
    m_running = true;
    m_thread = new pf::Thread("audio",&threadEntry, this, pf::Thread::PriorityHigh, 64 * 1024,
                              pf::cores::mask(pf::cores::Audio));
    m_thread->start();
}

AudioDevice::~AudioDevice()
{
    if (m_thread)
    {
        m_running = false;
        m_thread->join();
        delete m_thread;
    }
    if (m_port >= 0)
    {
        sceAudioOutOutput(m_port, nullptr);
        sceAudioOutReleasePort(m_port);
    }
}

x86::reg32 AudioDevice::portRate(x86::reg32 sampleRate)
{
    for (x86::reg32 rate : s_portRates)
    {
        if (rate == sampleRate)
            return rate;
    }
    return s_fallbackRate;
}

// A multiple of 64 frames (SceAudioOut granularity) close to s_blockMs.
x86::reg32 AudioDevice::grainFrames(x86::reg32 sampleRate)
{
    const x86::reg32 frames = (sampleRate * s_blockMs / 1000 + 63) & ~63u;
    return std::min(std::max<x86::reg32>(frames, SCE_AUDIO_MIN_LEN), s_maxGrain);
}

// Opens the port, or changes its rate. Audio thread, or the constructor before it starts.
bool AudioDevice::configurePort(x86::reg32 rate)
{
    const x86::reg32 grain = grainFrames(rate);
    int result;
    if (m_port < 0)
    {
        result = m_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, grain, rate, SCE_AUDIO_OUT_MODE_STEREO);
        if (m_port >= 0)
        {
            int volume[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
            sceAudioOutSetVolume(m_port, SceAudioOutChannelFlag(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH),
                                 volume);
        }
    }
    else
    {
        result = sceAudioOutSetConfig(m_port, grain, rate, SCE_AUDIO_OUT_MODE_STEREO);
    }
    if (result < 0)
    {
        pf::logError("audio: output at %u Hz failed: 0x%08x", rate, result);
        return false;
    }
    pf::LockGuard guard(m_mutex);
    m_rate = rate;
    m_grain = grain;
    pf::logInfo("audio: output %u Hz, %u frames per block", rate, grain);
    return true;
}

void AudioDevice::setOutputRate(x86::reg32 sampleRate)
{
    m_requestedRate.store(sampleRate);
}

void AudioDevice::play(AudioBuffer* buffer, bool looping)
{
    pf::LockGuard guard(m_mutex);
    buffer->m_looping = looping;
    if (!buffer->m_playing)
    {
        buffer->m_playing = true;
        m_playingBuffers.push_back(buffer);
    }
}

void AudioDevice::stop(AudioBuffer* buffer)
{
    pf::LockGuard guard(m_mutex);
    if (buffer->m_playing && !buffer->m_notifications.empty())
        buffer->notify(0, 0, true);
    buffer->m_playing = false;
    buffer->m_lastGain[0] = buffer->m_lastGain[1] = -1.0f;
    m_playingBuffers.erase(std::remove(m_playingBuffers.begin(), m_playingBuffers.end(), buffer), m_playingBuffers.end());
}

int AudioDevice::threadEntry(void* self)
{
    if (pf::perf::enabled())
        pf::perf::trackThread("audio");
    static_cast<AudioDevice*>(self)->run();
    return 0;
}

// sceAudioOutOutput returns once the port has room for the block, so the loop runs at the output rate and the
// buffers' play cursors advance in real time.
void AudioDevice::run()
{
    // timing_log: output level and playing buffers about every 5 s.
    const bool levels = pf::perf::enabled();
    x86::reg32 levelFrames = 0;
    x86::reg32 peak = 0;
    double squares = 0.0;
    x86::reg32 fullScale = 0;
    x86::reg32 saturated = 0;
    // audio_dump=1 writes what is played to audio.raw in the data folder (16-bit stereo at the output rate), for tests.
    FILE* dump = pf::Config::getBool("audio_dump", false) ? fopen("ux0:data/SuperChix76/audio.raw", "wb") : nullptr;
    // Volumes of the music and of everything else, in percent of what the game asks for.
    const x86::sreg32 music = volumeSetting("music_volume"), effects = volumeSetting("effects_volume");
    while (m_running)
    {
        const x86::reg32 wanted = portRate(m_requestedRate.load());
        if (wanted != m_rate && !configurePort(wanted) && wanted != s_fallbackRate)
            configurePort(s_fallbackRate);
        const x86::reg32 samples = m_grain * s_channelCount;
        memset(m_accumulator, 0, samples * sizeof(m_accumulator[0]));
        if (const Source source = m_source.load())
        {
            source(m_accumulator, m_grain, m_rate);
            for (x86::reg32 i = 0; music != s_unityGain && i < samples; ++i)
                m_accumulator[i] = (m_accumulator[i] * music) >> 15;
        }
        {
            pf::LockGuard guard(m_mutex);
            const x86::sreg32 master[s_channelCount] = { (m_masterGain[0] * effects) >> 15, (m_masterGain[1] * effects) >> 15 };
            for (std::vector<AudioBuffer*>::iterator it = m_playingBuffers.begin(); it != m_playingBuffers.end();)
            {
                if ((*it)->mixInto(m_accumulator, m_grain, m_rate, master))
                    ++it;
                else
                    it = m_playingBuffers.erase(it);
            }
        }
        for (x86::reg32 i = 0; i < samples; ++i)
            m_output[i] = limited(m_accumulator[i]);
        if (levels)
        {
            size_t playing;
            {
                pf::LockGuard guard(m_mutex);
                playing = m_playingBuffers.size();
            }
            for (x86::reg32 i = 0; i < samples; ++i)
            {
                const x86::sreg32 v = m_output[i];
                const x86::reg32 magnitude = x86::reg32(v < 0 ? -v : v);
                peak = std::max(peak, magnitude);
                squares += double(v) * double(v);
                fullScale += v >= 32767 || v <= -32768;
                saturated += v > 32767 || v < -32768;
            }
            levelFrames += m_grain;
            if (levelFrames >= m_rate * 5)
            {
                pf::logInfo("audio: peak %u rms %.0f full scale %u saturated %u over %u frames, %u buffers playing",
                            peak, std::sqrt(squares / (double(levelFrames) * s_channelCount)), fullScale, saturated,
                            levelFrames, unsigned(playing));
                levelFrames = 0;
                peak = 0;
                squares = 0.0;
                fullScale = 0;
                saturated = 0;
            }
        }
        // audio_log=1: what plays, about every 2 s.
        static const bool s_log = pf::Config::getBool("audio_log", false);
        static x86::reg32 s_logFrames = 0;
        if (s_log && (s_logFrames += m_grain) >= m_rate * 2)
        {
            s_logFrames = 0;
            pf::LockGuard guard(m_mutex);
            pf::logInfo("audio: %u buffers playing; listener at %.0f %.0f %.0f, rolloff %.2f, doppler %.2f, distance factor %.2f",
                        unsigned(m_playingBuffers.size()), m_listener.position[0], m_listener.position[1], m_listener.position[2],
                        m_listener.rolloffFactor, m_listener.dopplerFactor, m_listener.distanceFactor);
            for (const AudioBuffer* b : m_playingBuffers)
                b->describe(m_listener);
        }
        if (dump)
            fwrite(m_output, s_channelCount * sizeof(m_output[0]), m_grain, dump);
        sceAudioOutOutput(m_port, m_output);
    }
    if (dump)
        fclose(dump);
}

AudioBuffer::AudioBuffer(AudioDevice* device, WinApplication* app, x86::reg32 bufferSize, const AudioFormat& format, bool primary)
    :   m_device(device)
    ,   m_bufferSize(bufferSize)
    ,   m_memmap(std::make_shared<MemMap>(bufferSize, MemMap::Low, pf::perf::AllocSound))
    ,   m_data(&app->getMemory<x86::reg8>(m_memmap->getBlockStart()))
    ,   m_format(format)
    ,   m_position(0)
    ,   m_blockIndex(0)
    ,   m_blockFrames(0)
    ,   m_blockUs(0)
    ,   m_blockStartUs(0)
    ,   m_staleFrames(0)
    ,   m_phase(0)
    ,   m_frequency(0)
    ,   m_volume(0)
    ,   m_pan(0)
    ,   m_playing(false)
    ,   m_looping(false)
    ,   m_primary(primary)
{
    m_gain[0] = AudioDevice::s_unityGain;
    m_gain[1] = AudioDevice::s_unityGain;
    // A new buffer is zeroed, as on Windows.
    memset(&app->getMemory<x86::reg8>(m_memmap->getBlockStart()), 0, m_bufferSize);
}

AudioBuffer::AudioBuffer(const AudioBuffer& original)
    :   m_device(original.m_device)
    ,   m_bufferSize(original.m_bufferSize)
    ,   m_memmap(original.m_memmap)
    ,   m_spatial(original.m_spatial)
    ,   m_data(original.m_data)
    ,   m_format(original.m_format)
    ,   m_position(0)
    ,   m_blockIndex(0)
    ,   m_blockFrames(0)
    ,   m_blockUs(0)
    ,   m_blockStartUs(0)
    ,   m_staleFrames(0)
    ,   m_phase(0)
    ,   m_frequency(original.m_frequency)
    ,   m_volume(original.m_volume)
    ,   m_pan(original.m_pan)
    ,   m_playing(false)
    ,   m_looping(false)
    ,   m_primary(false)
{
    m_gain[0] = original.m_gain[0];
    m_gain[1] = original.m_gain[1];
}

AudioBuffer::~AudioBuffer()
{
    m_device->stop(this);
}

void AudioBuffer::setNotifications(const std::vector<AudioNotification>& notifications)
{
    pf::LockGuard guard(m_device->mutex());
    m_notifications = notifications;
}

// Sets the events of the offsets in the frames just consumed, and those waiting for the end.
void AudioBuffer::notify(x86::reg32 from, x86::reg32 frames, bool ended)
{
    const x86::reg32 frameBytes = m_format.frameBytes();
    const x86::reg32 ringFrames = m_bufferSize / frameBytes;
    for (const AudioNotification& n : m_notifications)
    {
        if (n.offset == ~x86::reg32(0) ? ended : (n.offset / frameBytes + ringFrames - from) % ringFrames < frames)
            Event::setHandle(n.event);
    }
}

// Software DirectSound3D: level falls with minimum / (minimum + rolloff * distance beyond it) up to the maximum
// distance, the direction pans with constant power, and speeds along the line between both shift the pitch.
void AudioBuffer::place(const AudioListener& l, float (&gain)[2], float& rate) const
{
    const AudioSpatial& s = m_spatial;
    gain[0] = gain[1] = rate = 1.0f;
    if (!s.enabled || s.mode == AudioSpatial::Disabled)
        return;
    const bool relative = s.mode == AudioSpatial::HeadRelative;
    float d[3], squared = 0.0f;
    for (int i = 0; i < 3; ++i)
    {
        d[i] = s.position[i] - (relative ? 0.0f : l.position[i]);
        squared += d[i] * d[i];
    }
    const float distance = std::sqrt(squared);
    float level = 1.0f;
    if (distance > s.minimum)
    {
        const float beyond = std::min(distance, s.maximum) - s.minimum;
        level = s.minimum / (s.minimum + l.rolloffFactor * std::max(beyond, 0.0f));
        if (s.muteAtMaximum && distance >= s.maximum)
            level = 0.0f;
    }
    if (distance < 1.0e-3f)
        return;
    const float right[3] = { relative ? 1.0f : l.top[1] * l.front[2] - l.top[2] * l.front[1],
                             relative ? 0.0f : l.top[2] * l.front[0] - l.top[0] * l.front[2],
                             relative ? 0.0f : l.top[0] * l.front[1] - l.top[1] * l.front[0] };
    const float across = (d[0] * right[0] + d[1] * right[1] + d[2] * right[2]) / distance;
    const float pan = std::max(-1.0f, std::min(1.0f, across)) * distance / (distance + 0.5f);
    const float angle = (pan + 1.0f) * 0.785398f;
    gain[0] = level * std::min(1.0f, std::cos(angle) * 1.414214f);
    gain[1] = level * std::min(1.0f, std::sin(angle) * 1.414214f);
    if (l.dopplerFactor > 0.0f && !relative)
    {
        float source = 0.0f, listener = 0.0f;       // speeds away from the listener and towards the buffer
        for (int i = 0; i < 3; ++i)
        {
            source += s.velocity[i] * d[i] / distance;
            listener += l.velocity[i] * d[i] / distance;
        }
        const float sound = 343.0f / std::max(l.distanceFactor, 1.0e-3f);
        const float divisor = std::max(sound + l.dopplerFactor * source, sound * 0.25f);
        rate = std::max(0.5f, std::min(2.0f, (sound + l.dopplerFactor * listener) / divisor));
    }
}

void AudioBuffer::play(bool looping)
{
    m_device->play(this, looping);
}

void AudioBuffer::stop()
{
    m_device->stop(this);
}

bool AudioBuffer::playing() const
{
    pf::LockGuard guard(m_device->mutex());
    return m_playing;
}

x86::reg32 AudioBuffer::lock() const
{
    return m_memmap->getBlockStart();
}

void AudioBuffer::unlock()
{
    pf::LockGuard guard(m_device->mutex());
    m_staleFrames = 0;
}

x86::reg32 AudioBuffer::position() const
{
    pf::LockGuard guard(m_device->mutex());
    if (!m_playing || m_blockFrames == 0)
        return m_position;
    const uint64_t elapsed = pf::ticksUs() - m_blockStartUs;
    if (elapsed >= m_blockUs)
        return m_position;
    const x86::reg32 frameBytes = m_format.frameBytes();
    const x86::reg32 ringFrames = m_bufferSize / frameBytes;
    const x86::reg32 played = x86::reg32(uint64_t(m_blockFrames) * elapsed / m_blockUs);
    return (m_blockIndex + played) % ringFrames * frameBytes;
}

void AudioBuffer::setPosition(x86::reg32 offset)
{
    pf::LockGuard guard(m_device->mutex());
    m_position = offset - offset % m_format.frameBytes();
    m_blockFrames = 0;
    m_phase = 0;
}

void AudioBuffer::setFormat(const AudioFormat& format)
{
    pf::LockGuard guard(m_device->mutex());
    m_format = format;
    m_position -= m_position % format.frameBytes();
    m_blockFrames = 0;
    m_phase = 0;
}

void AudioBuffer::setVolume(x86::sreg32 volume)
{
    pf::LockGuard guard(m_device->mutex());
    m_volume = volume;
    updateGain();
}

void AudioBuffer::setPan(x86::sreg32 pan)
{
    pf::LockGuard guard(m_device->mutex());
    m_pan = pan;
    updateGain();
}

void AudioBuffer::setFrequency(x86::reg32 frequency)
{
    pf::LockGuard guard(m_device->mutex());
    m_frequency = frequency;
}

// Pan attenuates the opposite channel. The primary buffer's volume and pan apply to the whole mix.
void AudioBuffer::describe(const AudioListener& listener) const
{
    float gain[2], rate, squared = 0.0f;
    place(listener, gain, rate);
    for (int i = 0; i < 3; ++i)
        squared += (m_spatial.position[i] - listener.position[i]) * (m_spatial.position[i] - listener.position[i]);
    double level = 0.0;
    const x86::reg32 samples = m_bufferSize / 2;
    for (x86::reg32 i = 0; m_format.bitsPerSample == 16 && i < samples; ++i)
        level += double(reinterpret_cast<const x86::sreg16*>(m_data)[i]) * reinterpret_cast<const x86::sreg16*>(m_data)[i];
    pf::logInfo("audio:   %u bytes, %u Hz of %u, %s, volume %d, rms %.2f, %s at %.1f (%.1f to %.1f), gain %.2f %.2f, rate %.2f", unsigned(m_bufferSize),
                unsigned(frequency()), unsigned(m_format.sampleRate), m_looping ? "loops" : "once", int(m_volume),
                std::sqrt(level / std::max<x86::reg32>(samples, 1)) / 32768.0, !m_spatial.enabled || m_spatial.mode == AudioSpatial::Disabled ? "2D"
                : m_spatial.mode == AudioSpatial::HeadRelative ? "relative" : "3D", std::sqrt(squared), m_spatial.minimum, m_spatial.maximum,
                gain[0], gain[1], rate);
}

void AudioBuffer::updateGain()
{
    x86::sreg32* gain = m_primary ? m_device->m_masterGain : m_gain;
    gain[0] = attenuationToGain(m_volume - std::max<x86::sreg32>(m_pan, 0));
    gain[1] = attenuationToGain(m_volume + std::min<x86::sreg32>(m_pan, 0));
}

bool AudioBuffer::mixInto(x86::sreg32* accumulator, x86::reg32 frames, x86::reg32 outputRate,
                          const x86::sreg32* masterGain)
{
    float place[2], rate;
    this->place(m_device->m_listener, place, rate);
    // Source frames per output frame, 16.16 fixed point.
    const x86::reg32 step = x86::reg32(double(frequency()) * rate * 65536.0 / outputRate);
    const x86::reg32 frameBytes = m_format.frameBytes();
    const x86::reg32 ringFrames = m_bufferSize / frameBytes;
    x86::reg32 index = m_position / frameBytes;
    // Frames left before a non-looping buffer ends.
    const x86::reg32 available = m_looping ? ~x86::reg32(0) : ringFrames - index;
    // The primary buffer is only written as a write-primary stream; a lap without new data plays silent.
    const bool stale = m_primary && m_staleFrames >= ringFrames;
    x86::sreg32 gain[2], ramp[2];
    for (int i = 0; i < 2; ++i)
    {
        const x86::sreg32 level = stale ? 0 : (m_gain[i] * masterGain[i]) >> 15;
        const float from = m_lastGain[i] < 0.0f ? place[i] : m_lastGain[i];
        gain[i] = x86::sreg32(level * from);
        ramp[i] = x86::sreg32(level * (place[i] - from) * 32768.0f / frames);
        m_lastGain[i] = place[i];
    }
    const bool silent = !gain[0] && !gain[1] && !ramp[0] && !ramp[1];
    const x86::reg32 startIndex = index;
    x86::reg32 consumed;
    if (silent)
        consumed = skipFrames(ringFrames, index, available, m_phase, step, frames);
    else if (m_format.bitsPerSample == 16)
    {
        const x86::sreg16* ring = reinterpret_cast<const x86::sreg16*>(m_data);
        if (m_format.channels == 2)
            consumed = mixFrames<x86::sreg16, 2>(ring, ringFrames, index, available, m_phase, step, gain, ramp, accumulator, frames);
        else
            consumed = mixFrames<x86::sreg16, 1>(ring, ringFrames, index, available, m_phase, step, gain, ramp, accumulator, frames);
    }
    else
    {
        if (m_format.channels == 2)
            consumed = mixFrames<x86::reg8, 2>(m_data, ringFrames, index, available, m_phase, step, gain, ramp, accumulator, frames);
        else
            consumed = mixFrames<x86::reg8, 1>(m_data, ringFrames, index, available, m_phase, step, gain, ramp, accumulator, frames);
    }
    m_staleFrames = std::min(m_staleFrames + consumed, ringFrames);
    m_blockIndex = m_position / frameBytes;
    m_blockFrames = consumed;
    m_blockUs = x86::reg32(uint64_t(frames) * 1000000 / outputRate);
    m_blockStartUs = pf::ticksUs();
    m_position = index * frameBytes;
    if (!m_notifications.empty())
        notify(startIndex, consumed, consumed >= available);
    if (consumed < available)
        return true;
    m_playing = false;
    m_phase = 0;
    m_lastGain[0] = m_lastGain[1] = -1.0f;
    return false;
}


}
