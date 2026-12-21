#ifndef LIB_THREAD_H_
#define LIB_THREAD_H_

#include <lib/winapp.h>
#include <atomic>
#include <vector>

namespace pf
{
class Thread;
class Semaphore;
}

namespace win32
{

class Thread : public GenericResource
{
public:
    Thread();
    Thread(WinApplication* app, x86::reg32 method, x86::reg32 parameter, x86::reg32 flags);
    ~Thread();

    Thread* duplicate()
    {
        return new Thread(*this);
    }

    void resume();
    void setPriority(int priority);
    void terminate();
    x86::reg32 threadId() const;
    static void sleep(x86::reg32 milliseconds);
    static x86::reg32 currentThreadId();
    static x86::reg32 registerHostThread();
    static void terminateAll();

private:
    struct Shared;

    Thread(const Thread& other);
    static int run(void* parameter);
    static void release(Shared* shared);
    static void join(Shared* shared);
    static void reapFinished();

    static std::vector<Shared*> s_live;

private:
    struct Shared
    {
        Shared(WinApplication* app, x86::reg32 entryPoint, x86::reg32 parameter, x86::reg32 flags);
        ~Shared();

        std::atomic<int>  m_refCount;
        WinApplication*   m_app;
        x86::reg32        m_entryPoint;
        x86::reg32        m_parameter;
        x86::reg32        m_flags;
        x86::reg32        m_threadId;
        std::atomic<int>  m_priority;
        std::atomic<bool> m_stop;
        std::atomic<bool> m_finished;
        pf::Semaphore*    m_semaphore;
        pf::Thread*       m_thread;
        x86::CPU          m_cpu;
    };

    Shared* m_shared;
};

}

#endif
