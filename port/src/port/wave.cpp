// The multimedia file I/O of winmm (RIFF files), and the IMA ADPCM decoder and the PCM converter of the audio compression
// manager.
#include <winapi/extra.h>
#include <winapi/support.h>
#include <lib/file.h>
#include <lib/heap.h>
#include <lib/winapp.h>
#include <platform/log.h>
#include "preload.h"
#include <algorithm>
#include <arm_acle.h>
#include <cstdio>
#include <cstring>
#include <memory>

namespace win32 { namespace winmm
{

namespace
{

const LONG BufferSize = 8192;
enum : DWORD { ErrorInvalidHandle = 5, ErrorCannotOpen = 259, ErrorCannotSeek = 262, ErrorChunkNotFound = 265 };
const DWORD Riff = 0x46464952, List = 0x5453494c;

// The position is the buffer's place in the file plus the next pointer, which the guest moves itself
// (mmioGetInfo, mmioSetInfo); the buffer is guest memory.
class MmioFile : public GenericResource
{
public:
    MmioFile(const std::string& path, const char* name) : m_name(name)
    {
        uint32_t size = 0;
        if (port::preload::find(path, &m_memory, &size))
            m_size = LONG(size);
        else if ((m_file = fopen(File::readHost(path).c_str(), "rb")) != nullptr)
        {
            fseek(m_file, 0, SEEK_END);
            m_size = LONG(ftell(m_file));
        }
        else
            return;
        m_buffer = m_next = m_end = heap::allocate(BufferSize, false);
    }
    ~MmioFile()
    {
        if (m_file)
            fclose(m_file);
        if (m_buffer)
            heap::release(m_buffer);
    }
    bool isOpen() const { return m_file || m_memory; }
    LONG position() const { return m_offset + LONG(m_next - m_buffer); }
    LONG size() const { return m_size; }
    LONG seek(LONG to)
    {
        if (to < 0)
            return -1;
        if (to >= m_offset && to <= m_offset + LONG(m_end - m_buffer))
            m_next = m_buffer + GuestPtr(to - m_offset);
        else
        {
            m_offset = to;
            m_next = m_end = m_buffer;
        }
        return to;
    }
    bool fill()
    {
        m_offset = position();
        size_t n = 0;
        if (m_memory)
        {
            n = size_t(std::max(LONG(0), std::min(BufferSize, m_size - m_offset)));
            memcpy(g_guestBase + m_buffer, m_memory + m_offset, n);
        }
        else
        {
            fseek(m_file, m_offset, SEEK_SET);
            n = fread(g_guestBase + m_buffer, 1, size_t(BufferSize), m_file);
        }
        m_next = m_buffer;
        m_end = m_buffer + GuestPtr(n);
        return n != 0;
    }
    LONG read(void* to, LONG count)
    {
        LONG done = 0;
        x86::reg8* out = static_cast<x86::reg8*>(to);
        while (done < count)
        {
            if (m_next >= m_end && !fill())
                break;
            const LONG n = std::min(count - done, LONG(m_end - m_next));
            memcpy(out + done, g_guestBase + m_next, size_t(n));
            m_next += GuestPtr(n);
            done += n;
        }
        return done;
    }

    FILE*       m_file = nullptr;
    const uint8_t* m_memory = nullptr;      // the file, if it is there as a whole (preload.h)
    std::string m_name;
    LONG        m_size = 0, m_offset = 0;
    GuestPtr    m_buffer = 0, m_next = 0, m_end = 0;
};

MmioFile* find(WinApplication* app, HANDLE handle)
{
    return dynamic_cast<MmioFile*>(app->getResource(handle));
}

}

HANDLE mmioOpenA(WinApplication* app, x86::CPU&, LPCSTR name, MMIOINFO* info, DWORD flags)
{
    if (!name || (flags & 3))
    {
        pf::logError("mmioOpen: %s with flags 0x%x is not supported", name ? name : "(memory)", unsigned(flags));
        if (info)
            info->wErrorRet = ErrorCannotOpen;
        return 0;
    }
    std::unique_ptr<MmioFile> file(new MmioFile(File::hostPath(name), name));
    if (!file->isOpen())
    {
        if (info)
            info->wErrorRet = ErrorCannotOpen;
        return 0;
    }
    return app->allocateResource(file.release());
}

DWORD mmioClose(WinApplication* app, x86::CPU&, HANDLE handle, UINT)
{
    return find(app, handle) && app->freeResource(handle) ? 0 : ErrorInvalidHandle;
}

LONG mmioRead(WinApplication* app, x86::CPU&, HANDLE handle, GuestPtr to, LONG count)
{
    MmioFile* file = find(app, handle);
    return file ? file->read(g_guestBase + to, count) : -1;
}

LONG mmioSeek(WinApplication* app, x86::CPU&, HANDLE handle, LONG offset, int origin)
{
    MmioFile* file = find(app, handle);
    if (!file)
        return -1;
    return file->seek(offset + (origin == 1 ? file->position() : origin == 2 ? file->size() : 0));
}

DWORD mmioGetInfo(WinApplication* app, x86::CPU&, HANDLE handle, MMIOINFO* info, UINT)
{
    MmioFile* file = find(app, handle);
    if (!file)
        return ErrorInvalidHandle;
    memset(info, 0, sizeof(*info));
    info->cchBuffer = BufferSize;
    info->pchBuffer = file->m_buffer;
    info->pchNext = file->m_next;
    info->pchEndRead = file->m_end;
    info->pchEndWrite = file->m_buffer + BufferSize;
    info->lBufOffset = file->m_offset;
    info->lDiskOffset = file->m_offset + LONG(file->m_end - file->m_buffer);
    info->hmmio = handle;
    return 0;
}

DWORD mmioSetInfo(WinApplication* app, x86::CPU&, HANDLE handle, const MMIOINFO* info, UINT)
{
    MmioFile* file = find(app, handle);
    if (!file)
        return ErrorInvalidHandle;
    if (info->pchNext >= file->m_buffer && info->pchNext <= file->m_end)
        file->m_next = info->pchNext;
    return 0;
}

DWORD mmioAdvance(WinApplication* app, x86::CPU& cpu, HANDLE handle, MMIOINFO* info, UINT)
{
    MmioFile* file = find(app, handle);
    if (!file)
        return ErrorInvalidHandle;
    if (info)
        mmioSetInfo(app, cpu, handle, info, 0);
    file->fill();
    return info ? mmioGetInfo(app, cpu, handle, info, 0) : 0;
}

DWORD mmioDescend(WinApplication* app, x86::CPU&, HANDLE handle, MMCKINFO* chunk, const MMCKINFO* parent, UINT flags)
{
    enum { FindChunk = 0x10, FindRiff = 0x20, FindList = 0x40 };
    MmioFile* file = find(app, handle);
    if (!file)
        return ErrorInvalidHandle;
    const DWORD id = flags & FindRiff ? Riff : flags & FindList ? List : chunk->ckid;
    const DWORD type = chunk->fccType;
    const LONG end = parent ? LONG(parent->dwDataOffset + parent->cksize) : file->size();
    for (;;)
    {
        DWORD header[2];
        const LONG at = file->position();
        if (at >= end || file->read(header, 8) != 8)
            return ErrorChunkNotFound;
        chunk->ckid = header[0];
        chunk->cksize = header[1];
        chunk->fccType = 0;
        chunk->dwDataOffset = DWORD(at) + 8;
        chunk->dwFlags = 0;
        const bool group = header[0] == Riff || header[0] == List;
        if (group && file->read(&chunk->fccType, 4) != 4)
            return ErrorChunkNotFound;
        const bool any = !(flags & (FindChunk | FindRiff | FindList));
        if (any || (header[0] == id && ((flags & FindChunk) || chunk->fccType == type)))
            return 0;
        file->seek(LONG(chunk->dwDataOffset + ((header[1] + 1) & ~1u)));
    }
}

DWORD mmioAscend(WinApplication* app, x86::CPU&, HANDLE handle, MMCKINFO* chunk, UINT)
{
    MmioFile* file = find(app, handle);
    if (!file)
        return ErrorInvalidHandle;
    return file->seek(LONG(chunk->dwDataOffset + ((chunk->cksize + 1) & ~1u))) < 0 ? ErrorCannotSeek : 0;
}

}

namespace msacm32
{

namespace
{

enum : DWORD { ErrorInvalidHandle = 5, ErrorInvalidParameter = 11, ErrorNotPossible = 512 };
enum : DWORD { StatusDone = 0x10000, StatusPrepared = 0x20000 };

struct Format { WORD tag, channels; DWORD rate, bytesPerSecond; WORD blockAlign, bits; };

Format format(const BYTE* p)
{
    Format f;
    memcpy(&f, p, sizeof(f));
    return f;
}

class Stream : public GenericResource
{
public:
    Format from, to;
    bool pcm() const { return from.tag == 1; }
    DWORD samplesPerBlock() const { return pcm() ? 1 : (from.blockAlign - 4u * from.channels) * 2 / from.channels + 1; }
};

Stream* find(WinApplication* app, HANDLE handle)
{
    return dynamic_cast<Stream*>(app->getResource(handle));
}

const int s_steps[89] = { 7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73,
    80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724,
    796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871,
    5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086,
    29794, 32767 };
const int s_indexSteps[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

// What a code does at each step: the change of the value, times 256, plus the next step.
struct Codes
{
    int32_t entry[89 * 16];
    Codes()
    {
        for (int index = 0; index < 89; ++index)
            for (int code = 0; code < 16; ++code)
            {
                const int step = s_steps[index];
                int d = step >> 3;
                if (code & 1) d += step >> 2;
                if (code & 2) d += step >> 1;
                if (code & 4) d += step;
                entry[index * 16 + code] = (code & 8 ? -d : d) * 256 + std::min(88, std::max(0, index + s_indexSteps[code & 7]));
            }
    }
};
const Codes s_codes;

struct Channel
{
    int32_t value, index;
    int16_t next(uint32_t code)
    {
        const int32_t e = s_codes.entry[index * 16 + int32_t(code)];
        value = saturate(value + (e >> 8));
        index = e & 0xff;
        return int16_t(value);
    }
    static int32_t saturate(int32_t v)
    {
#ifdef __ARM_FEATURE_SAT
        return __ssat(v, 16);
#else
        return std::min(32767, std::max(-32768, v));
#endif
    }
};

// 8 or 16 bits, one or two channels, the same rate.
void convertFrame(const Format& from, const BYTE* in, const Format& to, BYTE* out)
{
    int value[2];
    for (int i = 0; i < from.channels; ++i)
        value[i] = from.bits == 8 ? (int(in[i]) - 128) * 256 : int16_t(in[2 * i] | in[2 * i + 1] << 8);
    if (from.channels == 1)
        value[1] = value[0];
    if (to.channels == 1 && from.channels == 2)
        value[0] = (value[0] + value[1]) / 2;
    for (int i = 0; i < to.channels; ++i)
    {
        if (to.bits == 8)
            out[i] = BYTE((value[i] >> 8) + 128);
        else
        {
            out[2 * i] = BYTE(value[i]);
            out[2 * i + 1] = BYTE(value[i] >> 8);
        }
    }
}

// One block of bytes (the last one may be short); returns the sample frames written to out.
DWORD decodeBlock(const BYTE* in, DWORD bytes, int channels, int16_t* out, DWORD capacity)
{
    Channel c[2];
    if (bytes < 4u * channels || !capacity)
        return 0;
    for (int i = 0; i < channels; ++i)
    {
        c[i].value = int16_t(in[4 * i] | in[4 * i + 1] << 8);
        c[i].index = std::min<int>(in[4 * i + 2], 88);
        out[i] = int16_t(c[i].value);
    }
    DWORD frames = 1;
    for (DWORD at = 4u * channels; at + 4u * channels <= bytes && frames < capacity; at += 4u * channels)
    {
        const DWORD n = std::min<DWORD>(8, capacity - frames);
        for (int i = 0; i < channels; ++i)
        {
            uint32_t codes;                             // eight, the first in the lowest bits
            memcpy(&codes, in + at + 4 * i, 4);
            Channel channel = c[i];
            int16_t* to = out + frames * channels + i;
            for (DWORD k = 0; k < n; ++k, codes >>= 4, to += channels)
                *to = channel.next(codes & 15);
            c[i] = channel;
        }
        frames += n;
    }
    return frames;
}

}

DWORD acmMetrics(WinApplication*, x86::CPU&, HANDLE, UINT metric, LPDWORD value)
{
    if (metric != 50)   // ACM_METRIC_MAX_SIZE_FORMAT
        pf::logInfo("acmMetrics: metric %u", metric);
    *value = metric == 50 ? 50 : 0;
    return 0;
}

DWORD acmStreamOpen(WinApplication* app, x86::CPU&, LPDWORD stream, HANDLE, const BYTE* source, const BYTE* target, GuestPtr,
                    DWORD, DWORD, DWORD flags)
{
    const Format from = format(source), to = format(target);
    const auto plain = [](const Format& f) { return f.tag == 1 && (f.bits == 8 || f.bits == 16) && f.channels >= 1 && f.channels <= 2; };
    const bool adpcm = from.tag == 0x11 && from.bits == 4 && from.channels == to.channels && to.bits == 16;
    const bool supported = plain(to) && (adpcm || plain(from)) && from.rate == to.rate;
    if (!supported)
    {
        pf::logError("acmStreamOpen: format 0x%x %u ch %u Hz %u bit to 0x%x %u ch %u Hz %u bit is not supported",
                     from.tag, from.channels, unsigned(from.rate), from.bits, to.tag, to.channels, unsigned(to.rate), to.bits);
        return ErrorNotPossible;
    }
    if (flags & 1 || !stream)   // ACM_STREAMOPENF_QUERY
        return 0;
    Stream* s = new Stream;
    s->from = from;
    s->to = to;
    *stream = app->allocateResource(s);
    return 0;
}

DWORD acmStreamClose(WinApplication* app, x86::CPU&, HANDLE handle, DWORD)
{
    return find(app, handle) && app->freeResource(handle) ? 0 : ErrorInvalidHandle;
}

DWORD acmStreamSize(WinApplication* app, x86::CPU&, HANDLE handle, DWORD input, LPDWORD output, DWORD flags)
{
    const Stream* s = find(app, handle);
    if (!s)
        return ErrorInvalidHandle;
    const DWORD pcmBlock = s->samplesPerBlock() * s->to.blockAlign;
    if (flags & 1)      // ACM_STREAMSIZEF_DESTINATION: source bytes for a target size
        *output = input / pcmBlock * s->from.blockAlign;
    else
        *output = (input + s->from.blockAlign - 1) / s->from.blockAlign * pcmBlock;
    return *output ? 0 : ErrorNotPossible;
}

DWORD acmStreamPrepareHeader(WinApplication* app, x86::CPU&, HANDLE handle, ACMSTREAMHEADER* header, DWORD)
{
    if (!find(app, handle))
        return ErrorInvalidHandle;
    header->fdwStatus |= StatusPrepared;
    return 0;
}

DWORD acmStreamUnprepareHeader(WinApplication* app, x86::CPU&, HANDLE handle, ACMSTREAMHEADER* header, DWORD)
{
    if (!find(app, handle))
        return ErrorInvalidHandle;
    header->fdwStatus &= ~StatusPrepared;
    return 0;
}

DWORD acmStreamConvert(WinApplication* app, x86::CPU&, HANDLE handle, ACMSTREAMHEADER* header, DWORD flags)
{
    const Stream* s = find(app, handle);
    if (!s)
        return ErrorInvalidHandle;
    if (header->cbSrcLength && !MemMap::isGuestRange(header->pbSrc, header->cbSrcLength))
        return ErrorInvalidParameter;
    const bool wholeBlocks = (flags & 4) != 0;      // ACM_STREAMCONVERTF_BLOCKALIGN
    const DWORD block = s->from.blockAlign, frameBytes = s->to.blockAlign;
    DWORD used = 0, written = 0;
    if (s->pcm())
    {
        const DWORD frames = std::min(header->cbSrcLength / block, header->cbDstLength / frameBytes);
        for (DWORD i = 0; i < frames; ++i)
            convertFrame(s->from, g_guestBase + header->pbSrc + i * block, s->to, g_guestBase + header->pbDst + i * frameBytes);
        used = frames * block;
        written = frames * frameBytes;
    }
    while (!s->pcm() && used < header->cbSrcLength)
    {
        const DWORD bytes = std::min(block, header->cbSrcLength - used);
        const DWORD capacity = (header->cbDstLength - written) / frameBytes;
        if ((bytes < block && wholeBlocks) || capacity < (bytes == block ? s->samplesPerBlock() : 1))
            break;
        const DWORD frames = decodeBlock(g_guestBase + header->pbSrc + used, bytes, s->from.channels,
                                         reinterpret_cast<int16_t*>(g_guestBase + header->pbDst + written), capacity);
        used += bytes;
        written += frames * frameBytes;
    }
    header->cbSrcLengthUsed = used;
    header->cbDstLengthUsed = written;
    header->fdwStatus |= StatusDone;
    return 0;
}

}}
