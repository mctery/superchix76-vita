// The part of loadtime.py that runs at every block of instructions: adds up the cycles per function, alone and with what it calls,
// and follows the calls. Optional: the caches of the Vita's processor, which count for the large data of a track.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef int (*ReadRegister)(void* engine, int id, void* value);
typedef uint32_t (*NewBlock)(uint32_t address, uint32_t size);     // cycles * 16

enum { LR = 10, SP = 12 };          // UC_ARM_REG_*
typedef struct { uint32_t function, back, sp; uint64_t at; } Frame;
typedef struct { uint32_t from, to; uint64_t calls, cycles; } Edge;

static ReadRegister readRegister;
static NewBlock newBlock;
static uint32_t base, halves, functions;
static uint32_t* cost;
static const uint32_t* functionOf;  // of each halfword, + 1
static const uint8_t* isStart;
static uint64_t total, *self, *inclusive, *calls;
static uint32_t* depth;
static Frame stack[1 << 16];
static int top;
static Edge edges[1 << 18];

// ---- Caches --------------------------------------------------------------------------------------------------------
typedef struct { uint32_t sets, ways; uint32_t* tags; uint8_t* next; uint64_t misses; } Cache;
static Cache l1, l1i, l2;
static int caches;
static uint32_t costL2, costMemory, costUncachedRead, costUncachedWrite;    // cycles * 16
static struct { uint32_t from, to; } uncached[64];
static int uncachedCount;
static uint64_t stall, stallInstructions, uncachedReads, uncachedWrites;

static void make(Cache* c, uint32_t bytes, uint32_t ways)
{
    c->ways = ways;
    c->sets = bytes / 32 / ways;
    c->tags = calloc(c->sets * ways, 4);
    c->next = calloc(c->sets, 1);
}

static int touch(Cache* c, uint32_t line)
{
    uint32_t set = line & (c->sets - 1);
    uint32_t* t = c->tags + set * c->ways;
    for (uint32_t i = 0; i < c->ways; ++i)
        if (t[i] == line + 1)
            return 1;
    ++c->misses;
    t[c->next[set]] = line + 1;
    c->next[set] = (uint8_t)((c->next[set] + 1) % c->ways);
    return 0;
}

void memory(void* engine, int type, uint64_t address, int size, int64_t value, void* user)
{
    const uint32_t a = (uint32_t)address;
    const int write = type == 17;       // UC_MEM_WRITE
    for (int i = 0; i < uncachedCount; ++i)
    {
        if (a >= uncached[i].from && a < uncached[i].to)
        {
            if (write) ++uncachedWrites; else ++uncachedReads;
            stall += write ? costUncachedWrite : costUncachedRead;
            return;
        }
    }
    const uint32_t line = a >> 5;
    if (touch(&l1, line))
        return;
    const uint32_t c = touch(&l2, line) ? costL2 : costMemory;
    stall += write ? c / 4 : c;         // the store buffer hides most of a write
}

void addUncached(uint32_t from, uint32_t to) { if (uncachedCount < 64) { uncached[uncachedCount].from = from; uncached[uncachedCount++].to = to; } }

void useCaches(uint32_t second, uint32_t main, uint32_t uncachedRead, uint32_t uncachedWrite)
{
    caches = 1;
    costL2 = second * 16; costMemory = main * 16; costUncachedRead = uncachedRead * 16; costUncachedWrite = uncachedWrite * 16;
    make(&l1, 32 * 1024, 4);
    make(&l1i, 32 * 1024, 4);
    make(&l2, 2 * 1024 * 1024, 16);
}

// ---- Addresses that the processor refuses --------------------------------------------------------------------------
// ldm, ldrd, vldr and the like want multiples of four; vld1 and vst1 say what they want ([r3:64] is a multiple of eight). For
// each halfword the register with the address, if such an instruction is there, and the bits that have to be zero (from
// loadtime.py, the first time its block runs). Unicorn's hooks for memory do not survive this program.
static uint8_t *strict, *strictBits;
static struct { uint32_t place, address; uint64_t times; } wrong[256];
static int wrongPlaces;
static uint64_t checked;

void instruction(void* engine, uint64_t where, uint32_t size, void* user)
{
    const uint32_t i = ((uint32_t)where - base) >> 1;
    if (i >= halves || !strict[i])
        return;
    uint32_t address = 0;
    readRegister(engine, strict[i], &address);
    ++checked;
    if (!(address & strictBits[i]))
        return;
    int k = 0;
    while (k < wrongPlaces && wrong[k].place != (uint32_t)where)
        ++k;
    if (k == 256)
        return;
    if (k == wrongPlaces)
    {
        wrong[wrongPlaces].place = (uint32_t)where;
        wrong[wrongPlaces++].address = address;
    }
    ++wrong[k].times;
}

void useStrict(uint8_t* registers, uint8_t* bits) { strict = registers; strictBits = bits; }
int wrongCount(void) { return wrongPlaces; }
uint64_t wrongOf(int i, int what) { return what == 0 ? wrong[i].place : what == 1 ? wrong[i].address : wrong[i].times; }
uint64_t checkedAddresses(void) { return checked; }

// ---- Calls ---------------------------------------------------------------------------------------------------------
static void addEdge(uint32_t from, uint32_t to, uint64_t cycles)
{
    uint32_t i = (from * 2654435761u ^ to * 40503u) & ((1 << 18) - 1);
    while (edges[i].calls && (edges[i].from != from || edges[i].to != to))
        i = (i + 1) & ((1 << 18) - 1);
    edges[i].from = from;
    edges[i].to = to;
    ++edges[i].calls;
    edges[i].cycles += cycles;
}

static void pop(void)
{
    const Frame* f = &stack[--top];
    const uint64_t d = total - f->at;
    if (!--depth[f->function])
        inclusive[f->function] += d;
    addEdge(top ? stack[top - 1].function : 0, f->function, d);
}

void block(void* engine, uint64_t where, uint32_t size, void* user)
{
    const uint32_t address = (uint32_t)where, i = (address - base) >> 1;
    total += stall;                     // of the block before, with the functions it was in
    if (top && stall)
        self[stack[top - 1].function] += stall;
    stall = 0;
    if (top && stack[top - 1].back == address)
    {
        uint32_t sp = 0;
        readRegister(engine, SP, &sp);
        while (top && stack[top - 1].back == address && sp >= stack[top - 1].sp)
            pop();
    }
    if (i >= halves)
        return;
    const uint32_t f = functionOf[i];
    if (isStart[i])
    {
        uint32_t lr = 0, sp = 0;
        readRegister(engine, LR, &lr);
        readRegister(engine, SP, &sp);
        const Frame* last = top ? &stack[top - 1] : 0;
        const int loop = last && last->function == f && last->sp == sp && last->back == (lr & ~1u);      // back to the first line
        if (top < (1 << 16) && !loop)
        {
            stack[top].function = f;
            stack[top].back = lr & ~1u;
            stack[top].sp = sp;
            stack[top++].at = total;
            ++depth[f];
            ++calls[f];
        }
    }
    uint32_t c = cost[i];
    if (!c)
        c = cost[i] = newBlock(address, size);
    if (caches)
        for (uint32_t line = address >> 5; line <= (address + size - 1) >> 5; ++line)
            if (!touch(&l1i, line))
            {
                const uint32_t m = touch(&l2, line) ? costL2 : costMemory;
                c += m;
                stallInstructions += m;
            }
    total += c;
    self[top ? stack[top - 1].function : f] += c;
}

void init(ReadRegister read, NewBlock fresh, uint32_t codeBase, uint32_t codeHalves, uint32_t functionCount, const uint32_t* of, const uint8_t* starts)
{
    readRegister = read;
    newBlock = fresh;
    base = codeBase;
    halves = codeHalves;
    functions = functionCount;
    functionOf = of;
    isStart = starts;
    cost = calloc(halves, 4);
    self = calloc(functions, 8);
    inclusive = calloc(functions, 8);
    calls = calloc(functions, 8);
    depth = calloc(functions, 4);
}

void finish(void) { while (top) pop(); }
uint64_t cyclesNow(void) { return total; }
const uint64_t* selfCycles(void) { return self; }
const uint64_t* inclusiveCycles(void) { return inclusive; }
const uint64_t* callCounts(void) { return calls; }
const Edge* edgeTable(void) { return edges; }
int depthNow(void) { return top; }
uint32_t frameAt(int i) { return i < top ? stack[top - 1 - i].function : 0; }
void cacheCounts(uint64_t* out)
{
    out[0] = l1.misses; out[1] = l1i.misses; out[2] = l2.misses; out[3] = uncachedReads; out[4] = uncachedWrites; out[5] = stallInstructions / 16;
}
