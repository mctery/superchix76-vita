#include "preload.h"
#include "did3d.h"
#include "guestcode.h"
#include "pictures.h"

#include <lib/file.h>
#include <platform/config.h>
#include <platform/cores.h>
#include <platform/log.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/sysmem.h>

#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace port { namespace preload
{

namespace
{

struct Item
{
    enum State : uint8_t { Waiting, Reading, Ready, Gone };
    std::string path;
    uint32_t size;
    uint8_t* bytes;
    State state;
    uint8_t rank;               // the place of its folder in Order
    bool picture;               // a JPEG file
};

// The folders in the order the game needs them. Its first race is on Amazon.
const char* const Order[] = { "overlays/", "menu/", "levels/common/", "cars/", "sound/", "voice/", "levels/amazon/", "" };
const uint8_t KeptRanks = 4;    // pictures of the first folders are decoded once and kept
const uint8_t CommonRanks = 6;  // what comes before the tracks is needed for each of them

const uint32_t LeftForOthers = 60 * 1024 * 1024;        // of the memory for programs, the pictures' rooms among them

struct Store
{
    pf::Mutex lock{"preload", false};
    pf::CondVar done{"preload_done", lock};             // a file has been read, or could not be
    std::vector<Item> items;                            // stays as it is once it is there
    std::unordered_map<std::string, uint32_t> index;    // by path
    std::vector<uint32_t> queue;                        // the order to read them in
    size_t next = 0;
    std::string track;                                  // folder of the chosen track, with a separator at the end
    bool started = false, listed = false;
    uint32_t fromMemory = 0;                            // for the log: files served since the last line
    volatile bool pause = false;
};

Store& store()
{
    static Store s_store;
    return s_store;
}

std::string s_folder;           // ".../data/"

bool startsWith(const std::string& text, const std::string& start) { return !text.compare(0, start.size(), start); }

std::string lower(std::string s)
{
    for (char& c : s)
        c = char(tolower(c));
    return s;
}

void list(const std::string& folder, std::vector<Item>& items)
{
    for (const win32::WIN32_FIND_DATAA& data : win32::File::list(folder.substr(0, folder.size() - 1)))
    {
        const std::string path = folder + lower(data.cFileName);
        if (data.cFileName[0] == '.')
            continue;
        if (data.dwFileAttributes & 16)
        {
            list(path + "/", items);
            continue;
        }
        const std::string type = path.size() > 4 ? path.substr(path.size() - 4) : "";
        uint8_t rank = 0;
        while (!startsWith(path, s_folder + Order[rank]))
            ++rank;
        items.push_back(Item{ path, data.nFileSizeLow, nullptr, Item::Waiting, rank, type == ".jpg" || type == ".jpm" });
    }
}

uint32_t room(uint32_t size) { return (size + 63) & ~63u; }

// One piece of memory for all files. Physically continuous memory is what nothing else in the port asks for.
uint8_t* allocate(uint32_t size)
{
    SceKernelFreeMemorySizeInfo info = {};
    info.size = sizeof(info);
    sceKernelGetFreeMemorySize(&info);
    const uint32_t megabytes = (size + 0xfffff) & ~0xfffffu;
    SceUID block = -1;
    if (uint32_t(info.size_phycont) >= megabytes)
        block = sceKernelAllocMemBlock("preload", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_RW, megabytes, nullptr);
    if (block < 0 && uint32_t(info.size_user) >= megabytes + LeftForOthers)
        block = sceKernelAllocMemBlock("preload", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, megabytes, nullptr);
    void* base = nullptr;
    if (block < 0 || sceKernelGetMemBlockBase(block, &base) < 0)
    {
        pf::logInfo("preload: no memory for %u KB (0x%08x; free: user %d KB, phycont %d KB)", unsigned(size / 1024), unsigned(block),
                    info.size_user / 1024, info.size_phycont / 1024);
        return nullptr;
    }
    return static_cast<uint8_t*>(base);
}

bool readWhole(const Item& item)
{
    static const int s_delay = pf::Config::getInt("preload_delay", 0);      // tests: a slow memory card
    if (s_delay)
        pf::sleepMs(uint32_t(s_delay));
    for (int tries = 0; tries < 2; ++tries)             // an open file does not survive that the Vita is put to sleep
    {
        const SceUID file = sceIoOpen(win32::File::readHost(item.path).c_str(), SCE_O_RDONLY, 0);     // or the installer's
        if (file < 0)
            return false;
        uint32_t done = 0;
        int n = 0;
        while (done < item.size && (n = sceIoRead(file, item.bytes + done, item.size - done)) > 0)
            done += uint32_t(n);
        uint8_t more;
        const bool good = done == item.size && sceIoRead(file, &more, 1) == 0;      // neither shorter nor longer than its folder says
        sceIoClose(file);
        if (good)
            return true;
    }
    return false;
}

// With the lock held: hands a JPEG file that is in memory to the helpers, if the game will need it.
void decode(Store& s, const Item& item)
{
    if (!item.picture)
        return;
    if (item.rank < KeptRanks)
        pictures::expect(pictures::Kept, item.bytes, item.size);
    else if (!s.track.empty() && startsWith(item.path, s.track))
        pictures::expect(pictures::Track, item.bytes, item.size);
}

// With the lock held, which is given back while the card is busy.
void load(Store& s, Item& item)
{
    item.state = Item::Reading;
    s.lock.unlock();
    const bool good = readWhole(item);
    s.lock.lock();
    item.state = good ? Item::Ready : Item::Gone;
    if (good)
        decode(s, item);
    else
        pf::logInfo("preload: %s not read", item.path.c_str());
    s.done.broadcast();
}

int reader(void*)
{
    Store& s = store();
    const uint32_t start = pf::ticksMs();
    std::vector<Item> items;
    list(s_folder, items);
    const uint32_t listed = pf::ticksMs() - start;
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.rank < b.rank; });
    uint32_t size = 0;
    for (const Item& item : items)
        size += room(item.size);
    uint8_t* place = size ? allocate(size) : nullptr;
    if (!place)
        return 0;
    pictures::start();
    for (Item& item : items)
    {
        item.bytes = place;
        place += room(item.size);
    }
    const uint32_t count = uint32_t(items.size());
    {
        pf::LockGuard guard(s.lock);
        s.items.swap(items);
        for (uint32_t i = 0; i < count; ++i)
        {
            s.index[s.items[i].path] = i;
            s.queue.push_back(i);
        }
        s.listed = true;
        while (s.next < s.queue.size())
        {
            Item& item = s.items[s.queue[s.next]];
            if (s.pause)
            {
                s.lock.unlock();
                pf::sleepMs(200);
                s.lock.lock();
                continue;                               // the queue may have changed
            }
            ++s.next;
            if (item.state == Item::Waiting)
                load(s, item);
        }
    }
    pf::logInfo("preload: %u files, %u KB in memory after %u ms (listing %u ms)", unsigned(count), unsigned(size / 1024),
                unsigned(pf::ticksMs() - start), unsigned(listed));
    return 0;
}

// The folder of the chosen track: its name is in the list of the tracks.
std::string chosenTrack()
{
    const x86::reg32 Tracks = 0x4da330, First = 8, Size = 0x158, Folder = 0x44;
    using sc76::native::word;
    const x86::reg32 tracks = word(Tracks);
    if (!tracks)
        return std::string();
    const x86::reg32 chosen = word(tracks + 4);
    if (chosen >= 64)
        return std::string();
    const char* name = sc76::native::at<char>(tracks + First + Size * chosen + Folder);
    if (strnlen(name, 64) == 64 || !name[0])
        return std::string();
    return win32::File::hostPath(name) + "/";
}

// Another track has been chosen: its files are read before those of the others, and its pictures take the place of theirs.
void prefer(const std::string& track)
{
    Store& s = store();
    pf::LockGuard guard(s.lock);
    if (!s.listed || s.track == track)
        return;
    s.track = track;
    pictures::clear(pictures::Track);
    std::stable_partition(s.queue.begin() + s.next, s.queue.end(), [&s, &track](uint32_t i) {
        return s.items[i].rank < CommonRanks || startsWith(s.items[i].path, track);
    });
    for (const Item& item : s.items)
        if (item.state == Item::Ready && item.rank >= KeptRanks)
            decode(s, item);
}

}

void start(const std::string& folder)
{
    if (!pf::Config::getBool("preload", true))
        return;
    s_folder = folder + "data/";
    Store& s = store();
    s.started = true;
    pictures::counts();                                 // this module's data as well is made before there is a second thread
    static pf::Thread s_reader("preload", &reader, nullptr, pf::Thread::PriorityLow, 64 * 1024, pf::cores::mask(pf::cores::Io));
    s_reader.start();
}

bool find(const std::string& path, const uint8_t** bytes, uint32_t* size)
{
    Store& s = store();
    if (!s.started || !startsWith(path, s_folder))
        return false;
    pf::LockGuard guard(s.lock);
    const auto known = s.index.find(path);
    if (known == s.index.end())
        return false;
    Item& item = s.items[known->second];
    if (item.state == Item::Waiting)
        load(s, item);
    while (item.state == Item::Reading)
        s.done.wait();
    if (item.state != Item::Ready)
        return false;
    *bytes = item.bytes;
    *size = item.size;
    ++s.fromMemory;
    return true;
}

void drop(const std::string& path)
{
    Store& s = store();
    if (!s.started || !startsWith(path, s_folder))
        return;
    pf::LockGuard guard(s.lock);
    const auto known = s.index.find(path);
    if (known == s.index.end())
        return;
    Item& item = s.items[known->second];
    while (item.state == Item::Reading)
        s.done.wait();
    item.state = Item::Gone;
}

namespace
{

void logLoading(const char* what, uint32_t ms)
{
    Store& s = store();
    const pictures::Counts c = pictures::counts();
    const did3d::Shown d = did3d::shown();
    pf::logInfo("loading: %s in %u ms, %u files from memory, pictures: %u read ahead, %u waited for, %u by the game itself; shown %u, %u ms",
                what, unsigned(ms), unsigned(s.fromMemory), unsigned(c.ready), unsigned(c.waited), unsigned(c.own), unsigned(d.pictures),
                unsigned(d.waited));
}

}

void follow(uint32_t state)
{
    enum : uint32_t { Menu = 5, LoadRace = 6, Lights = 0xd, Finish = 0x13 };
    static uint32_t s_state = 0, s_since = 0, s_look = 0;
    static bool s_loading = false;
    Store& s = store();
    const uint32_t now = pf::ticksMs();
    if (state != s_state)
    {
        if (state == LoadRace)
        {
            const std::string track = chosenTrack();
            if (!track.empty())
                prefer(track);
        }
        s.pause = state >= Lights && state < Finish;
        pictures::pause(s.pause);
        if (state == Lights && s_loading)
            logLoading("race", now - s_since);
        if (state == Menu || state == LoadRace)
        {
            s_loading = true;
            s.fromMemory = 0;
            pictures::counts();
            did3d::shown();
        }
        else
            s_loading = false;
        s_state = state;
        s_since = now;
        return;
    }
    if (state != Menu)
        return;
    if (s_loading)                                      // the second time in the menu: it is there
    {
        logLoading("menu", now - s_since);
        s_loading = false;
    }
    // The player has settled on a track: its pictures are decoded before the race is started.
    static std::string s_seen;
    if (now - s_look < 250)
        return;
    s_look = now;
    const std::string track = chosenTrack();
    if (!track.empty() && track == s_seen)
        prefer(track);
    s_seen = track;
}

}}
