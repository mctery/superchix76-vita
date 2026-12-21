#ifndef LIB_EVENT_H_
#define LIB_EVENT_H_
#include <lib/winapp.h>
#include <vector>

namespace win32
{

struct EventWaiter;

class Event : public GenericResource
{
public:
    enum Kind
    {
        AutoReset,
        ManualReset,
        Semaphore,
        Mutex
    };

    Event(Kind kind, bool initialState, x86::reg32 count = 0, x86::reg32 maximum = 0);
    ~Event();

    void reset();
    x86::reg32 pulse();
    void registerHandle(x86::reg32 handle);
    static void registerAlias(x86::reg32 handle, Event* event);
    static void unregisterAlias(x86::reg32 handle);
    static bool setHandle(x86::reg32 handle);
    static bool isHandleSet(x86::reg32 handle);
    void set();
    static bool releaseSemaphore(x86::reg32 handle, x86::reg32 count, x86::reg32* previous);
    static bool releaseMutex(x86::reg32 handle, x86::reg32 threadId);
    static x86::reg32 wait(x86::CPU& cpu, const x86::reg32* handles, size_t count, bool waitAll, x86::sreg32 timeout,
                           x86::reg32 threadId);
    static void broadcastTerminate();

    static void init();
    static void fini();

private:
    bool signaledFor(const EventWaiter& waiter) const;
    void take(const EventWaiter& waiter);
    void release();
    static bool tryComplete(EventWaiter& waiter);

    std::vector<EventWaiter*>   m_waiters;
    std::vector<x86::reg32>     m_handles;
    Kind                        m_kind;
    bool                        m_isSet;
    x86::reg32                  m_count;
    x86::reg32                  m_maximum;
    x86::reg32                  m_owner;
};

}

#endif
