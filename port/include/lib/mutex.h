#ifndef LIB_MUTEX_H_
#define LIB_MUTEX_H_

#include <lib/winapp.h>
#include <platform/sync.h>
#include <memory>

namespace win32
{

class Mutex : public GenericResource
{
public:
    enum Kind
    {
        Lightweight,
        Kernel,
        KernelPriority
    };

    explicit Mutex(const char* name, Kind kind = Lightweight);
    ~Mutex();

    void lock();
    void unlock();
    bool tryLock();

    x86::reg32 getResourceIndex() const { return m_resourceIndex; }

private:
    std::unique_ptr<pf::Mutex>      m_kernel;
    std::unique_ptr<pf::LwMutex>    m_light;
};

}

#endif
