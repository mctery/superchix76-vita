#include <lib/winapp.h>
#include <lib/foreigncode.h>
#include <lib/mutex.h>
#include <lib/event.h>
#include <lib/library.h>
#include <lib/scheduler.h>
#include <lib/teb.h>
#include <lib/thread.h>
#include <lib/timer.h>
#include <winapi/types.h>
#include <x86.h>

#include <winapi/com.h>
#include <winapi/ddraw.h>
#include <winapi/kernel32.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <atomic>
#include <cstring>
#include <vector>

namespace win32
{

static x86::reg32 s_resourceIndex;
static std::atomic<int> s_resourceCount{0};

static const x86::reg32 ThreadLockOffset     = teb::HostLock;
static const x86::reg32 ThreadControlOffset  = teb::HostControl;

static const uint32_t PreemptSpinUs = 500;

static std::atomic<int> s_levelWaiters[scheduler::LevelCount];

static std::atomic<bool> s_lockHeld{false};
static const uint32_t SpinClockMask = 15;

struct ThreadMemory
{
    MemMap* block;
    MemMap* stack;
};
static std::vector<ThreadMemory> s_threadMemory;
static pf::LwMutex s_threadMemoryLock("thread_memory");

class ThreadMemoryLease
{
public:
    ThreadMemoryLease()
    {
        pf::LwLockGuard guard(s_threadMemoryLock);
        if (s_threadMemory.empty())
        {
            m_memory = ThreadMemory{ new MemMap(teb::Size, MemMap::Low, pf::perf::AllocThread),
                                     new MemMap(1024 * 1024, MemMap::Low, pf::perf::AllocThread) };
        }
        else
        {
            m_memory = s_threadMemory.back();
            s_threadMemory.pop_back();
        }
    }

    ~ThreadMemoryLease()
    {
        pf::LwLockGuard guard(s_threadMemoryLock);
        s_threadMemory.push_back(m_memory);
    }

    const MemMap& block() const { return *m_memory.block; }
    const MemMap& stack() const { return *m_memory.stack; }

private:
    ThreadMemoryLease(const ThreadMemoryLease&) = delete;
    ThreadMemoryLease& operator=(const ThreadMemoryLease&) = delete;
    ThreadMemory m_memory;
};

static void freeThreadMemory()
{
    pf::LwLockGuard guard(s_threadMemoryLock);
    for (const ThreadMemory& memory : s_threadMemory)
    {
        delete memory.stack;
        delete memory.block;
    }
    s_threadMemory.clear();
}

static const x86::reg32 s_initialMethodSlotBits = 10;

static ForeignCodeResolver s_foreignCodeResolver = nullptr;

void setForeignCodeResolver(ForeignCodeResolver resolver)
{
    s_foreignCodeResolver = resolver;
}

[[noreturn]] static void missingMethod(x86::reg32 address)
{
    pf::logError("dynamic_call: no method registered at guest address 0x%08x", address);
    __builtin_trap();
}

static void callAddressZero(WinApplication* application, x86::CPU& cpu)
{
    RC_USE(application);
    RC_USE(cpu);
    missingMethod(0);
}

GenericResource::GenericResource()
    :   m_resourceIndex(0)
{
    s_resourceCount.fetch_add(1);
}

GenericResource::~GenericResource()
{
    RC_ASSERT(m_resourceIndex == 0);
    s_resourceCount.fetch_sub(1);
}

void GenericResource::setResourceIndex(x86::reg32 resourceIndex)
{
    RC_ASSERT(!resourceIndex || !m_resourceIndex);
    m_resourceIndex = resourceIndex;
}

x86::reg32 GenericResource::getResourceIndex() const
{
    return m_resourceIndex;
}


WinApplication::WinApplication(const char* appName, x86::reg32 baseAddress, const std::vector<Section>& sections)
    :   m_appName(nullptr)
    ,   m_appNameW(nullptr)
    ,   m_env(nullptr)
    ,   m_executionContext(new Mutex("ExecutionContext", Mutex::KernelPriority))
    ,   m_preemptWaiters(0)
    ,   m_contextDepth(0)
    ,   m_resourceContext(new Mutex("Resource"))
    ,   m_methodSlots((x86::reg32(1) << s_initialMethodSlotBits) + 1, MethodSlot{0, &callAddressZero})
    ,   m_methodShift(32 - s_initialMethodSlotBits)
    ,   m_cpu{}
{
    MemMap::init(baseAddress, sections);
    m_appName = new MemMap(4096);
    m_appNameW = new MemMap(4096);
    m_env = new MemMap(4096);
    ddraw::s_dDrawRegistry->registerSymbols(this);
    kernel32::registerModules(this);
    scheduler::configureGameThreads();
    Event::init();
    Timer::init();
    com::InitialiseComMemory(this);
    strcpy(&getMemory<char>(m_appName->getBlockStart()), appName);
    getMemory<char>(m_env->getBlockStart()) = 0;
    WCHAR* wchar = &getMemory<WCHAR>(m_appNameW->getBlockStart());
    for (const char* appNameW = appName; *appNameW; ++wchar, ++appNameW)
    {
        *wchar = WCHAR(*appNameW);
    }
    *wchar = 0;
}

WinApplication::~WinApplication()
{
    Timer::fini();
    Thread::terminateAll();
    freeThreadMemory();
    delete m_appNameW;
    delete m_appName;
    m_resourceContext->lock();
    while (!m_resources.empty())
    {
        std::map<x86::reg32, GenericResource*>::iterator it = --m_resources.end();
        GenericResource* resource = it->second;
        m_resources.erase(it);
        resource->setResourceIndex(0);
        delete resource;
    }
    m_resourceContext->unlock();
    Event::fini();
    MemMap::fini();
    delete m_resourceContext;
    delete m_executionContext;
    RC_ASSERT(s_resourceCount.load() == 0);
}

void WinApplication::setEnvironment(std::initializer_list<const char*> variables)
{
    char* block = &getMemory<char>(m_env->getBlockStart());
    const char* const end = block + m_env->getBlockSize() - 1;
    for (const char* variable : variables)
    {
        const size_t length = strlen(variable) + 1;
        if (block + length >= end)
            break;
        memcpy(block, variable, length);
        block += length;
    }
    *block = 0;
}

x86::reg32 WinApplication::allocateResourceFixed(GenericResource *resource, x86::reg32 fixedHandle)
{
    RC_ASSERT((fixedHandle < 0x20000) || (fixedHandle > 0x20000 + 0x30000));
    m_resourceContext->lock();
    resource->setResourceIndex(fixedHandle);
    bool inserted = m_resources.insert(std::make_pair(fixedHandle, resource)).second;
    RC_ASSERT(inserted);
    m_resourceContext->unlock();
    return fixedHandle;
}

x86::reg32 WinApplication::allocateResource(GenericResource *resource)
{
    m_resourceContext->lock();
    x86::reg32 resourceIndex = ++s_resourceIndex + 0x20000;
    resource->setResourceIndex(resourceIndex);
    bool inserted = m_resources.insert(std::make_pair(resourceIndex, resource)).second;
    RC_ASSERT(inserted);
    m_resourceContext->unlock();
    return resourceIndex;
}

GenericResource* WinApplication::getResource(x86::reg32 resource)
{
    GenericResource* result = nullptr;
    m_resourceContext->lock();
    std::map<x86::reg32, GenericResource*>::iterator it = m_resources.find(resource);
    if (it != m_resources.end())
    {
        result = it->second;
    }
    else
    {
        result = nullptr;
    }
    m_resourceContext->unlock();
    return result;
}

bool WinApplication::freeResource(x86::reg32 resource)
{
    m_resourceContext->lock();
    std::map<x86::reg32, GenericResource*>::iterator it = m_resources.find(resource);
    if (it == m_resources.end())
    {
        m_resourceContext->unlock();
        return false;
    }
    GenericResource* object = it->second;
    m_resources.erase(it);
    m_resourceContext->unlock();
    object->setResourceIndex(0);
    delete object;
    return true;
}

void WinApplication::reserveMethods(x86::reg32 count)
{
    while (count * 4 > methodSlotCount())
        growMethodTable();
}

void WinApplication::registerMethod(x86::reg32 pointer, Method method)
{
    RC_ASSERT(pointer != 0);
    RC_ASSERT(m_methodNames.find(pointer) == m_methodNames.end());
    m_methodNames[pointer] = std::move(method.name);
    if (m_methodNames.size() * 2 > methodSlotCount())
        growMethodTable();
    insertMethod(pointer, method.method);
}

MethodPtr WinApplication::replaceMethod(x86::reg32 pointer, MethodPtr method)
{
    const MethodPtr previous = findMethod(pointer);
    insertMethod(pointer, method);
    return previous;
}

const char* WinApplication::getMethodName(x86::reg32 address) const
{
    std::unordered_map<x86::reg32, std::string>::const_iterator it = m_methodNames.find(address);
    return it != m_methodNames.end() ? it->second.c_str() : nullptr;
}

x86::reg32 WinApplication::addressOf(MethodPtr method) const
{
    for (const MethodSlot& slot : m_methodSlots)
    {
        if (slot.address && slot.method == method)
            return slot.address;
    }
    return 0;
}

MethodPtr WinApplication::findMethod(x86::reg32 address) const
{
    const x86::reg32 mask = methodSlotCount() - 1;
    for (x86::reg32 i = methodSlot(address); ; i = (i + 1) & mask)
    {
        const MethodSlot& slot = m_methodSlots[i];
        if (slot.address == address)
            return slot.method;
        if (slot.address == 0)
        {
            if (const MethodPtr foreign = s_foreignCodeResolver ? s_foreignCodeResolver(address) : nullptr)
                return foreign;
            missingMethod(address);
        }
    }
}

void WinApplication::insertMethod(x86::reg32 address, MethodPtr method)
{
    const x86::reg32 mask = methodSlotCount() - 1;
    x86::reg32 i = methodSlot(address);
    while (m_methodSlots[i].address != 0 && m_methodSlots[i].address != address)
        i = (i + 1) & mask;
    m_methodSlots[i] = MethodSlot{address, method};
}

void WinApplication::growMethodTable()
{
    std::vector<MethodSlot> slots(methodSlotCount() * 2 + 1, MethodSlot{0, &callAddressZero});
    slots.swap(m_methodSlots);
    --m_methodShift;
    for (std::vector<MethodSlot>::const_iterator it = slots.begin(); it != slots.end(); ++it)
    {
        if (it->address)
            insertMethod(it->address, it->method);
    }
}

int WinApplication::runThread(x86::CPU& cpu, x86::reg32 entryPoint, std::initializer_list<x86::reg32> arguments,
                              bool threadLock, bool preempts)
{
    if (!m_cpu.terminate)
    {
        const ThreadMemoryLease memory;
        const x86::reg32 block = memory.block().getBlockStart();
        const x86::reg32 stackTop = memory.stack().getBlockStart() + memory.stack().getBlockSize();
        memset(&getMemory<x86::reg8>(block), 0, teb::Size);
        cpu.init(block, entryPoint);
        getMemory<x86::reg32>(block + teb::ExceptionList) = 0xffffffff;
        getMemory<x86::reg32>(block + teb::StackBase) = stackTop;
        getMemory<x86::reg32>(block + teb::StackLimit) = memory.stack().getBlockStart();
        getMemory<x86::reg32>(block + teb::Self) = block;
        getMemory<x86::reg32>(block + teb::ProcessId) = teb::GuestProcessId;
        getMemory<x86::reg32>(block + teb::ThreadId) = Thread::currentThreadId();
        getMemory<Mutex*>(block + ThreadLockOffset) = threadLock ? m_executionContext : nullptr;
        if (preempts)
            scheduler::raiseCurrentLevel(scheduler::LevelAboveNormal);
        getMemory<ThreadControl*>(block + ThreadControlOffset) = scheduler::currentControl();
        LockContext ctx(*this, cpu);
        cpu.esp = stackTop - 8 - 4 * x86::reg32(arguments.size());
        x86::reg32 slot = cpu.esp + 4;
        for (x86::reg32 argument : arguments)
        {
            getMemory<x86::reg32>(slot) = argument;
            slot += 4;
        }
        getMemory<x86::reg32>(cpu.esp) = 0;
        dynamic_call(entryPoint, cpu);
        return int(cpu.eax);
    }
    else
    {
        return 0;
    }
}

static void acquire(Mutex* executionContext, scheduler::Level level, std::atomic<int>& preemptWaiters)
{
    if (level == scheduler::LevelNormal)
    {
        executionContext->lock();
        return;
    }
    const bool timed = pf::perf::timed();
    const uint32_t start = timed ? pf::perf::now() : 0;
    s_levelWaiters[level].fetch_add(1, std::memory_order_relaxed);
    preemptWaiters.fetch_add(1, std::memory_order_relaxed);
    const uint32_t spinStart = pf::ticksUsLow();
    bool owned = executionContext->tryLock();
    for (uint32_t spin = 1; !owned; ++spin)
    {
        if (!s_lockHeld.load(std::memory_order_relaxed))
            owned = executionContext->tryLock();
        if (!owned && (spin & SpinClockMask) == 0 && pf::ticksUsLow() - spinStart >= PreemptSpinUs)
            break;
    }
    if (!owned)
        executionContext->lock();
    preemptWaiters.fetch_sub(1, std::memory_order_relaxed);
    s_levelWaiters[level].fetch_sub(1, std::memory_order_relaxed);
    if (timed)
        pf::perf::preemptWait(pf::perf::now() - start);
}

static uint32_t s_heldSince = 0;
static bool     s_gameReleased = false;
static uint32_t s_gameReleasedAt = 0;
static int      s_gameBlock = pf::perf::BlockOther;

void WinApplication::lockContext(const x86::CPU& cpu)
{
    if (const LockForward forward = m_lockForward.load(std::memory_order_acquire))
    {
        if (forward(LockOpLock, cpu))
            return;
    }
    Mutex* executionContext = getMemory<Mutex*>(cpu.efs + ThreadLockOffset);
    RC_ASSERT(executionContext);
    if (!executionContext)
        return;
    ThreadControl* control = getMemory<ThreadControl*>(cpu.efs + ThreadControlOffset);
    const scheduler::Level level = scheduler::level(control);
    const bool timed = pf::perf::timed();
    const uint32_t start = timed ? pf::perf::now() : 0;
    acquire(executionContext, level, m_preemptWaiters);
    ++m_contextDepth;
    s_lockHeld.store(true, std::memory_order_relaxed);
    while (scheduler::anySuspended() && m_contextDepth == 1 && scheduler::mustPark(control) && !cpu.terminate)
    {
        --m_contextDepth;
        s_lockHeld.store(false, std::memory_order_relaxed);
        executionContext->unlock();
        scheduler::park(control, cpu);
        acquire(executionContext, level, m_preemptWaiters);
        ++m_contextDepth;
        s_lockHeld.store(true, std::memory_order_relaxed);
    }
    if (timed && m_contextDepth == 1)
    {
        const uint32_t acquired = pf::perf::now();
        s_heldSince = acquired;
        if (s_gameReleased && pf::perf::gameHolder(scheduler::holder(control)))
        {
            s_gameReleased = false;
            pf::perf::gameBlocked(pf::perf::Block(s_gameBlock), acquired - s_gameReleasedAt, acquired - start);
        }
    }
}

void WinApplication::unlockContext(const x86::CPU& cpu)
{
    if (const LockForward forward = m_lockForward.load(std::memory_order_acquire))
    {
        if (forward(LockOpUnlock, cpu))
            return;
    }
    Mutex* executionContext = getMemory<Mutex*>(cpu.efs + ThreadLockOffset);
    RC_ASSERT(executionContext);
    if (executionContext)
    {
        if (pf::perf::timed() && m_contextDepth == 1)
        {
            const uint32_t released = pf::perf::now();
            ThreadControl* control = getMemory<ThreadControl*>(cpu.efs + ThreadControlOffset);
            const pf::perf::Holder holder = scheduler::holder(control);
            pf::perf::held(holder, scheduler::holderSlot(control), released - s_heldSince);
            if (pf::perf::gameHolder(holder))
            {
                s_gameReleased = true;
                s_gameReleasedAt = released;
                s_gameBlock = pf::perf::g_nextBlock;
            }
        }
        pf::perf::g_nextBlock = pf::perf::BlockOther;
        if (--m_contextDepth == 0)
        {
            s_lockHeld.store(false, std::memory_order_relaxed);
            pf::perf::count(pf::perf::CountRelease);
        }
        executionContext->unlock();
    }
}

#if defined(__arm__)
extern "C" void rcYieldFromStub(win32::WinApplication* app, const x86::CPU* cpu)
{
    win32::WinApplication::yieldFromStub(app, cpu);
}

asm(R"(
    .text
    .p2align 2
    .global rc_yield_stub
    .type rc_yield_stub, %function
    .thumb
    .thumb_func
rc_yield_stub:
    push {r0-r4, r12, lr}
    vpush {d0-d7}
    vpush {d16-d31}
    vmrs r2, fpscr
    push {r2, r3}
    mov r4, sp
    bic r2, r4, #7
    mov sp, r2
    bl rcYieldFromStub
    mov sp, r4
    pop {r2, r3}
    vmsr fpscr, r2
    vpop {d16-d31}
    vpop {d0-d7}
    pop {r0-r4, r12, pc}
    .size rc_yield_stub, .-rc_yield_stub
)");
#endif

void WinApplication::yieldContext(const x86::CPU& cpu)
{
    if (getMemory<Mutex*>(cpu.efs + ThreadLockOffset) != m_executionContext || m_contextDepth != 1)
        return;
    const int level = scheduler::level(getMemory<ThreadControl*>(cpu.efs + ThreadControlOffset));
    auto higherWaits = [level]()
    {
        for (int waiting = level + 1; waiting < scheduler::LevelCount; ++waiting)
        {
            if (s_levelWaiters[waiting].load(std::memory_order_relaxed) != 0)
                return true;
        }
        return false;
    };
    if (!higherWaits())
        return;
    if (const LockForward forward = m_lockForward.load(std::memory_order_acquire))
    {
        if (forward(LockOpYield, cpu))
            return;
    }
    const bool timed = pf::perf::timed();
    const uint32_t start = timed ? pf::perf::now() : 0;
    pf::perf::count(pf::perf::CountYield);
    pf::perf::blocking(pf::perf::BlockPreempt);
    unlockContext(cpu);
    const uint32_t spinStart = pf::ticksUsLow();
    for (uint32_t spin = 1; higherWaits(); ++spin)
    {
        if ((spin & SpinClockMask) == 0 && pf::ticksUsLow() - spinStart >= PreemptSpinUs)
            break;
    }
    lockContext(cpu);
    if (timed)
        pf::perf::add(pf::perf::Preempted, pf::perf::now() - start);
}

void WinApplication::terminate()
{
    m_cpu.terminate = true;
}

}
