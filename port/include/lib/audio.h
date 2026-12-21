#ifndef LIB_AUDIO_H_
#define LIB_AUDIO_H_
#include <lib/winapp.h>
#include <lib/memmap.h>
#include <platform/sync.h>
#include <atomic>
#include <memory>
#include <vector>

namespace win32
{

class AudioBuffer;

struct AudioFormat
{
    x86::reg32 channels;
    x86::reg32 bitsPerSample;
    x86::reg32 sampleRate;

    x86::reg32 frameBytes() const { return channels * bitsPerSample / 8; }
};

struct AudioListener
{
    float position[3] = { 0, 0, 0 }, velocity[3] = { 0, 0, 0 };
    float front[3] = { 0, 0, 1 }, top[3] = { 0, 1, 0 };
    float distanceFactor = 1.0f, rolloffFactor = 1.0f, dopplerFactor = 1.0f;
};

struct AudioSpatial
{
    enum { Normal, HeadRelative, Disabled };

    bool        enabled = false;
    bool        muteAtMaximum = false;
    x86::reg32  mode = Normal;
    float       position[3] = { 0, 0, 0 }, velocity[3] = { 0, 0, 0 };
    float       minimum = 1.0f, maximum = 1.0e9f;
};

struct AudioNotification
{
    x86::reg32  offset, event;
};

class AudioDevice : public GenericResource
{
    friend class AudioBuffer;
public:
    static constexpr x86::reg32 s_channelCount = 2;
    static constexpr x86::reg32 s_defaultRate = 44100;
    static constexpr x86::reg32 s_maxGrain = 1024;
    static constexpr x86::sreg32 s_unityGain = 1 << 15;
    static constexpr AudioFormat s_outputFormat = { s_channelCount, 16, s_defaultRate };

    AudioDevice();
    ~AudioDevice();

    void play(AudioBuffer* buffer, bool looping);
    void stop(AudioBuffer* buffer);
    pf::Mutex& mutex() { return m_mutex; }
    AudioListener& listener() { return m_listener; }
    void setOutputRate(x86::reg32 sampleRate);
    typedef void (*Source)(x86::sreg32* accumulator, x86::reg32 frames, x86::reg32 rate);
    void setSource(Source source)                   { m_source.store(source); }

private:
    static int threadEntry(void* self);
    void run();
    static x86::reg32 portRate(x86::reg32 sampleRate);
    static x86::reg32 grainFrames(x86::reg32 sampleRate);
    bool configurePort(x86::reg32 rate);

private:
    int                         m_port;
    pf::Mutex                   m_mutex;
    std::vector<AudioBuffer*>   m_playingBuffers;
    AudioListener               m_listener;
    std::atomic<Source>         m_source{ nullptr };
    x86::sreg32                 m_masterGain[s_channelCount];
    x86::reg32                  m_rate;
    x86::reg32                  m_grain;
    std::atomic<x86::reg32>     m_requestedRate;
    std::atomic<bool>           m_running;
    pf::Thread*                 m_thread;
    x86::sreg32                 m_accumulator[s_maxGrain * s_channelCount];
    x86::sreg16                 m_output[s_maxGrain * s_channelCount];
};

class AudioBuffer : public GenericResource
{
    friend class AudioDevice;
public:
    static constexpr x86::reg32 s_primaryBufferBytes = 4096 * AudioDevice::s_channelCount * sizeof(x86::sreg16);

    AudioBuffer(AudioDevice* device, WinApplication* app, x86::reg32 bufferSize, const AudioFormat& format, bool primary);
    explicit AudioBuffer(const AudioBuffer& original);
    ~AudioBuffer();

    void acquire()                      { ++m_references; }
    bool release()                      { return --m_references == 0; }

    AudioDevice* device() const         { return m_device; }
    AudioSpatial& spatial()             { return m_spatial; }
    void setNotifications(const std::vector<AudioNotification>& notifications);

    x86::reg32 bufferSize() const       { return m_bufferSize; }
    bool primary() const                { return m_primary; }
    const AudioFormat& format() const   { return m_format; }
    x86::sreg32 volume() const          { return m_volume; }
    x86::sreg32 pan() const             { return m_pan; }
    x86::reg32 frequency() const        { return m_frequency ? m_frequency : m_format.sampleRate; }
    bool looping() const                { return m_looping; }

    void play(bool looping);
    void stop();
    bool playing() const;
    x86::reg32 lock() const;
    void unlock();
    x86::reg32 position() const;
    void setPosition(x86::reg32 offset);

    void setFormat(const AudioFormat& format);
    void setVolume(x86::sreg32 volume);
    void setPan(x86::sreg32 pan);
    void setFrequency(x86::reg32 frequency);

private:
    bool mixInto(x86::sreg32* accumulator, x86::reg32 frames, x86::reg32 outputRate, const x86::sreg32* masterGain);
    void updateGain();
    void describe(const AudioListener& listener) const;
    void place(const AudioListener& listener, float (&gain)[2], float& rate) const;
    void notify(x86::reg32 from, x86::reg32 frames, bool ended);

private:
    AudioDevice*        m_device;
    int                 m_references = 1;
    x86::reg32          m_bufferSize;
    std::shared_ptr<MemMap> m_memmap;
    AudioSpatial        m_spatial;
    float               m_lastGain[2] = { -1.0f, -1.0f };
    std::vector<AudioNotification> m_notifications;
    const x86::reg8*    m_data;
    AudioFormat         m_format;
    x86::reg32          m_position;
    x86::reg32          m_blockIndex;
    x86::reg32          m_blockFrames;
    x86::reg32          m_blockUs;
    uint64_t            m_blockStartUs;
    x86::reg32          m_staleFrames;
    x86::reg32          m_phase;
    x86::reg32          m_frequency;
    x86::sreg32         m_volume;
    x86::sreg32         m_pan;
    x86::sreg32         m_gain[AudioDevice::s_channelCount];
    bool                m_playing;
    bool                m_looping;
    bool                m_primary;
};

}

#endif
