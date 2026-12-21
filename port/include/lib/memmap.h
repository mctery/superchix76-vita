#ifndef LIB_MEMMAP_H
#define LIB_MEMMAP_H

#include <x86.h>
#include <vector>

namespace pf { namespace perf { enum Alloc : int; } }

namespace win32
{

class Mutex;

extern x86::reg8* const g_guestBase;

struct Section
{
    const x86::reg8*    data;
    x86::reg32          baseAddress;
    x86::reg32          size;
};

class MemMap
{
public:
    enum Placement
    {
        Low,
        High
    };
    typedef bool (*Reclaim)();

    typedef void (*Report)();

    MemMap(x86::reg32 size, Placement placement = Low, pf::perf::Alloc kind = pf::perf::Alloc(0));
    ~MemMap();
    static MemMap* tryCreate(x86::reg32 size, Placement placement, pf::perf::Alloc kind);

    x86::reg32 getBlockStart() const  { return s_addressOffset + m_block * 4096; }
    x86::reg32 getBlockSize() const   { return m_blockCount * 4096; }

    static void init(x86::reg32 baseAddress, const std::vector<Section>& sections);
    static void fini();
    static MemMap* findBlock(x86::reg32 memIndex);
    static bool isGuestRange(x86::reg32 address, x86::reg32 size);
    static void setReclaim(Reclaim reclaim);
    static void addReport(Report report);
    static void report(x86::reg32 requested);

    static void fillDebugGraph(x86::reg16* graph);
    static void fillDebugGraph(x86::reg32* graph);
private:
    struct Unplaced {};
    MemMap(x86::reg32 size, pf::perf::Alloc kind, Unplaced);
    bool place(x86::reg32 size, Placement placement);

    static x86::reg32 findLow(x86::reg32 count);
    static x86::reg32 findHigh(x86::reg32 count);

    x86::reg32 m_block;
    x86::reg32 m_blockCount;
    int        m_kind;

private:
    static x86::reg8*           s_blocks;
    static x86::reg32           s_blockCount;
    static x86::reg32           s_blockSize;
    static x86::reg32           s_sectionSize;
    static x86::reg32           s_addressOffset;
    static x86::reg32           s_lowFree;
    static x86::reg32           s_highFree;
    static Reclaim              s_reclaim;
    static Mutex*               s_lock;
    static std::vector<MemMap*> s_memMaps;
};

}

#endif
