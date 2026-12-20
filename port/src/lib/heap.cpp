#include <lib/heap.h>
#include <lib/memmap.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/sync.h>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace win32 { namespace heap
{

namespace
{

const x86::reg32 Granularity = 16;
const x86::reg32 ChunkSize = 1024 * 1024;
// Blocks up to this size come from size classes; larger ones are guest memory blocks of their own.
const x86::reg32 LargeSize = 256 * 1024;

struct Block
{
    x86::reg32  size;       // requested
    int         sizeClass;  // -1 for a large block
};

// The live blocks by address, which is a multiple of 16 and not 0. SuperChix '76 has 37,000 of them in a race and allocates and
// frees 60,000 while a track loads: places one behind the other in memory, a power of two of them and at most half taken.
class BlockTable
{
public:
    BlockTable() : m_places(size_t(1) << m_bits) {}

    Block* find(x86::reg32 address)
    {
        for (size_t i = first(address); m_places[i].address; i = next(i))
            if (m_places[i].address == address)
                return &m_places[i].block;
        return nullptr;
    }
    void insert(x86::reg32 address, const Block& block)
    {
        if (Block* known = find(address))
        {
            *known = block;
            return;
        }
        if (++m_count * 2 > m_places.size())
            grow();
        put(Place{ address, block });
    }
    void erase(x86::reg32 address)
    {
        size_t hole = first(address);
        while (m_places[hole].address != address)
        {
            if (!m_places[hole].address)
                return;
            hole = next(hole);
        }
        // Those behind it move up, unless they are before their own first place then.
        for (size_t i = next(hole); m_places[i].address; i = next(i))
        {
            const size_t wanted = first(m_places[i].address), mask = m_places.size() - 1;
            if (((i - wanted) & mask) >= ((i - hole) & mask))
            {
                m_places[hole] = m_places[i];
                hole = i;
            }
        }
        m_places[hole].address = 0;
        --m_count;
    }

private:
    struct Place { x86::reg32 address; Block block; };

    size_t first(x86::reg32 address) const  { return (address >> 4) * 2654435769u >> (32 - m_bits); }
    size_t next(size_t i) const             { return (i + 1) & (m_places.size() - 1); }
    void put(const Place& place)
    {
        size_t i = first(place.address);
        while (m_places[i].address)
            i = next(i);
        m_places[i] = place;
    }
    void grow()
    {
        std::vector<Place> old(size_t(2) << m_bits);
        old.swap(m_places);
        ++m_bits;
        for (const Place& place : old)
            if (place.address)
                put(place);
    }

    unsigned            m_bits = 14;
    size_t              m_count = 0;
    std::vector<Place>  m_places;
};

struct State
{
    pf::LwMutex                                 mutex{"heap", true};    // recursive for the report
    std::vector<x86::reg32>                     classSizes;     // ascending
    std::vector<std::vector<x86::reg32>>        freeLists;      // per class
    BlockTable                                  blocks;
    std::unordered_map<x86::reg32, MemMap*>     large;
    std::vector<MemMap*>                        chunks;
    x86::reg32                                  chunkNext = 0;  // next free byte of the last chunk
    x86::reg32                                  chunkEnd = 0;
    x86::reg32                                  used = 0;
    x86::reg32                                  smallChunks = 0;

    State()
    {
        // 16-byte steps to 1 KB, then about 1/8 growth, 16-byte aligned, up to LargeSize.
        for (x86::reg32 size = Granularity; size <= 1024; size += Granularity)
            classSizes.push_back(size);
        for (x86::reg32 size = 1024; size < LargeSize; )
        {
            size = (size + size / 8 + Granularity - 1) & ~(Granularity - 1);
            classSizes.push_back(size < LargeSize ? size : LargeSize);
        }
        freeLists.resize(classSizes.size());
        MemMap::addReport(&report);
    }

    static void report();

    int classOf(x86::reg32 size) const
    {
        size_t low = 0, high = classSizes.size();
        while (low < high)
        {
            const size_t mid = (low + high) / 2;
            if (classSizes[mid] < size)
                low = mid + 1;
            else
                high = mid;
        }
        return int(low);
    }

    // Carves a block of a class out of the current chunk; a new chunk when it does not fit, smaller than ChunkSize
    // when no free range of ChunkSize is left.
    x86::reg32 carve(x86::reg32 size)
    {
        if (chunkEnd - chunkNext < size)
        {
            MemMap* chunk = MemMap::tryCreate(ChunkSize, MemMap::Low, pf::perf::AllocHeapChunk);
            if (!chunk)
            {
                if (!smallChunks++)
                    pf::logInfo("heap: no free range of %u KB in guest memory, chunks of the block size from here",
                                ChunkSize / 1024);
                chunk = new MemMap(size, MemMap::Low, pf::perf::AllocHeapChunk);
            }
            chunks.push_back(chunk);
            chunkNext = chunk->getBlockStart();
            chunkEnd = chunkNext + chunk->getBlockSize();
        }
        const x86::reg32 address = chunkNext;
        chunkNext += size;
        return address;
    }
};

State& state()
{
    static State s_state;
    return s_state;
}

// Called from the guest memory exhaustion report, possibly by the thread that holds the mutex.
void State::report()
{
    State& s = state();
    pf::LwLockGuard guard(s.mutex);
    x86::reg32 chunkBytes = 0, freeBytes = 0, largeBytes = 0;
    for (const MemMap* chunk : s.chunks)
        chunkBytes += chunk->getBlockSize();
    for (size_t c = 0; c < s.freeLists.size(); ++c)
        freeBytes += x86::reg32(s.freeLists[c].size()) * s.classSizes[c];
    for (const auto& block : s.large)
        largeBytes += block.second->getBlockSize();
    pf::logInfo("memory: heap %u KB in live blocks; %u chunks %u KB (%u KB free in size classes, %u KB uncarved, %u "
                "small); %u large blocks %u KB", s.used / 1024, unsigned(s.chunks.size()), chunkBytes / 1024,
                freeBytes / 1024, (s.chunkEnd - s.chunkNext) / 1024, s.smallChunks, unsigned(s.large.size()),
                largeBytes / 1024);
}

}

x86::reg32 allocate(x86::reg32 size, bool zero)
{
    State& s = state();
    const x86::reg32 rounded = size ? (size + Granularity - 1) & ~(Granularity - 1) : Granularity;
    x86::reg32 address;
    int sizeClass = -1;
    {
        pf::LwLockGuard guard(s.mutex);
        if (rounded <= LargeSize)
        {
            sizeClass = s.classOf(rounded);
            std::vector<x86::reg32>& list = s.freeLists[sizeClass];
            if (!list.empty())
            {
                address = list.back();
                list.pop_back();
            }
            else
            {
                address = s.carve(s.classSizes[sizeClass]);
            }
        }
        else
        {
            MemMap* block = new MemMap(rounded, MemMap::Low, pf::perf::AllocHeapLarge);
            address = block->getBlockStart();
            s.large[address] = block;
        }
        s.blocks.insert(address, Block{size, sizeClass});
        s.used += size;
    }
    if (zero)
        memset(g_guestBase + address, 0, size);
    return address;
}

bool release(x86::reg32 address)
{
    State& s = state();
    MemMap* large = nullptr;
    {
        pf::LwLockGuard guard(s.mutex);
        const Block* known = s.blocks.find(address);
        if (!known)
            return false;
        s.used -= known->size;
        if (known->sizeClass >= 0)
        {
            s.freeLists[known->sizeClass].push_back(address);
        }
        else
        {
            const auto block = s.large.find(address);
            large = block->second;
            s.large.erase(block);
        }
        s.blocks.erase(address);
    }
    delete large;
    return true;
}

x86::reg32 size(x86::reg32 address)
{
    State& s = state();
    pf::LwLockGuard guard(s.mutex);
    const Block* known = s.blocks.find(address);
    return known ? known->size : 0xffffffff;
}

x86::reg32 used()
{
    State& s = state();
    pf::LwLockGuard guard(s.mutex);
    return s.used;
}

}}
