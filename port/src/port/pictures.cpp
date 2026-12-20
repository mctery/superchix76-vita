#include "pictures.h"

#include <platform/config.h>
#include <platform/cores.h>
#include <platform/log.h>
#include <platform/sync.h>
#include <platform/time.h>
#include <psp2/kernel/sysmem.h>
#include <arm_neon.h>
#include <algorithm>
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <vector>

extern "C" {
#include "../third_party/jpeg/jpeglib.h"
}

namespace port { namespace pictures
{

namespace
{

// ---- Reading one file ----------------------------------------------------------------------------------------------

struct Errors
{
    jpeg_error_mgr manager;         // first: the library knows only this part
    jmp_buf back;
};

void leave(j_common_ptr c)          { longjmp(reinterpret_cast<Errors*>(c->err)->back, 1); }
void quiet(j_common_ptr)            {}

// A row of grey pixels, at the end of the place for a row of three bytes a pixel, to that row.
void spread(uint8_t* row, uint32_t width)
{
    const uint8_t* grey = row + 2 * width;
    uint32_t x = 0;
    for (; x + 8 <= width; x += 8)              // what is written ends before the next pixel to read
    {
        const uint8x8_t v = vld1_u8(grey + x);
        vst3_u8(row + 3 * x, (uint8x8x3_t{ { v, v, v } }));
    }
    for (; x < width; ++x)
    {
        const uint8_t v = grey[x];
        row[3 * x] = row[3 * x + 1] = row[3 * x + 2] = v;
    }
}

// Reads a JPEG file. place(bytes) says where the pixels go; null ends it. False for damaged files as well (the library only
// warns of them), so that d5use.dll decides what they look like.
template<class Place> bool read(const uint8_t* file, uint32_t bytes, Place place, Picture* picture)
{
    jpeg_decompress_struct c;
    Errors errors;
    c.err = jpeg_std_error(&errors.manager);
    errors.manager.error_exit = leave;
    errors.manager.output_message = quiet;
    if (setjmp(errors.back))
    {
        jpeg_destroy_decompress(&c);
        return false;
    }
    jpeg_create_decompress(&c);
    jpeg_mem_src(&c, file, bytes);
    uint8_t* pixels = nullptr;
    bool good = jpeg_read_header(&c, TRUE) == JPEG_HEADER_OK && (c.out_color_space == JCS_RGB || c.out_color_space == JCS_GRAYSCALE)
        && (pixels = place(c.image_width * c.image_height * 3)) != nullptr;
    if (good)
    {
        jpeg_start_decompress(&c);
        const uint32_t width = c.output_width, row = width * 3;
        const bool grey = c.output_components == 1;
        while (c.output_scanline < c.output_height)
        {
            JSAMPROW rows[8];
            const uint32_t first = c.output_scanline;
            uint32_t count = c.output_height - first;
            count = count > 8 ? 8 : count;
            for (uint32_t i = 0; i < count; ++i)
                rows[i] = pixels + (first + i) * row + (grey ? 2 * width : 0);
            const uint32_t done = jpeg_read_scanlines(&c, rows, count);
            for (uint32_t i = 0; grey && i < done; ++i)
                spread(pixels + (first + i) * row, width);
        }
        jpeg_finish_decompress(&c);
        *picture = Picture{ c.output_width, c.output_height, pixels };
        good = errors.manager.num_warnings == 0;
    }
    jpeg_destroy_decompress(&c);
    return good;
}

// ---- Reading ahead -------------------------------------------------------------------------------------------------

struct Item
{
    enum State : uint8_t { Waiting, Reading, Ready, Failed };
    const uint8_t* file;
    uint32_t bytes;
    State state;
    Picture picture;
};

// The pictures of a set go into one piece of memory, one behind the other. Kept: menu 17.5 MB, overlays 1.9, levels/common 3.7,
// cars 1.7. A track: 9.9 MB at most (Desert).
const uint32_t MB = 1024 * 1024, RoomSize[SetCount] = { 26 * MB, 11 * MB };
const uint32_t LeftForOthers = 16 * MB;             // of the memory for programs
const int MostHelpers = 3;

struct Room
{
    std::vector<Item> items;
    size_t next = 0;                                // the first item that may be waiting
    uint8_t* bytes = nullptr;
    uint32_t used = 0;
    int reading = 0;                                // helpers that write into it
};

struct Store
{
    pf::Mutex lock{"pictures", false};
    pf::CondVar done{"pictures_done", lock};        // an item is ready or failed
    pf::Semaphore work{"pictures_work", 0};
    Room rooms[SetCount];
    pf::Thread* helpers[MostHelpers] = {};
    Counts counts = {};
    volatile bool paused = false;
};

Store& store()
{
    static Store s_store;
    return s_store;
}

int helper(void*)
{
    Store& s = store();
    for (;;)
    {
        s.work.wait();
        while (s.paused)
            pf::sleepMs(100);
        pf::LockGuard guard(s.lock);
        // Those of the track first: a race is about to be loaded.
        Room* room = nullptr;
        for (Room* r : { &s.rooms[Track], &s.rooms[Kept] })
        {
            while (r->next < r->items.size() && r->items[r->next].state != Item::Waiting)
                ++r->next;
            if (!room && r->next < r->items.size())
                room = r;
        }
        if (!room)
            continue;
        const size_t at = room->next++;
        const uint32_t size = room == &s.rooms[Track] ? RoomSize[Track] : RoomSize[Kept];
        room->items[at].state = Item::Reading;
        const Item item = room->items[at];
        ++room->reading;
        s.lock.unlock();
        Picture picture = {};
        const bool good = read(item.file, item.bytes, [&s, room, size](uint32_t bytes) -> uint8_t* {
            pf::LockGuard inner(s.lock);
            if (bytes > size - room->used)
                return nullptr;
            uint8_t* const place = room->bytes + room->used;
            room->used += (bytes + 63) & ~63u;
            return place;
        }, &picture);
        s.lock.lock();
        // clear() waits for the helpers, so the item is still the same.
        room->items[at].picture = picture;
        room->items[at].state = good ? Item::Ready : Item::Failed;
        --room->reading;
        s.done.broadcast();
    }
    return 0;
}

std::vector<uint8_t> s_own;         // the picture that get() read itself

}

void start()
{
    Store& s = store();
    const int wanted = std::min(pf::Config::getInt("picture_helpers", MostHelpers), pf::cores::hasCore3() ? 3 : 2);
    if (wanted <= 0)
        return;
    for (int i = 0; i < SetCount; ++i)
    {
        SceKernelFreeMemorySizeInfo info = {};
        info.size = sizeof(info);
        sceKernelGetFreeMemorySize(&info);
        if (uint32_t(info.size_user) < RoomSize[i] + LeftForOthers)
        {
            pf::logInfo("pictures: no memory to read ahead, %u KB are free", unsigned(info.size_user) / 1024);
            break;
        }
        const SceUID block = sceKernelAllocMemBlock("pictures", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, RoomSize[i], nullptr);
        void* base = nullptr;
        if (block < 0 || sceKernelGetMemBlockBase(block, &base) < 0)
        {
            pf::logInfo("pictures: no memory to read ahead (0x%08x)", unsigned(block));
            break;
        }
        pf::LockGuard guard(s.lock);
        s.rooms[i].bytes = static_cast<uint8_t*>(base);
    }
    // Below every other thread of their core: they only use the time that the picture and the sound leave.
    const int masks[MostHelpers] = { pf::Thread::Cpu1, pf::Thread::Cpu2, pf::Thread::Cpu3 };
    for (int i = 0; i < wanted; ++i)
    {
        s.helpers[i] = new pf::Thread("pictures", &helper, nullptr, 180, 128 * 1024, masks[i]);
        s.helpers[i]->start();
    }
    SceKernelFreeMemorySizeInfo info = {};
    info.size = sizeof(info);
    sceKernelGetFreeMemorySize(&info);
    pf::logInfo("pictures: %d helpers, memory for the menu %s, for a track %s; %d KB left", wanted, s.rooms[Kept].bytes ? "yes" : "no",
                s.rooms[Track].bytes ? "yes" : "no", info.size_user / 1024);
}

void pause(bool paused) { store().paused = paused; }

void expect(Set set, const uint8_t* file, uint32_t bytes)
{
    Store& s = store();
    pf::LockGuard guard(s.lock);
    if (!s.rooms[set].bytes)
        return;
    s.rooms[set].items.push_back(Item{ file, bytes, Item::Waiting, Picture{} });
    s.work.post();
}

void clear(Set set)
{
    Store& s = store();
    pf::LockGuard guard(s.lock);
    Room& room = s.rooms[set];
    room.next = room.items.size();                  // nothing new is begun
    while (room.reading)
        s.done.wait();
    room.items.clear();
    room.next = 0;
    room.used = 0;
}

bool get(const uint8_t* file, uint32_t bytes, Picture* picture)
{
    Store& s = store();
    {
        pf::LockGuard guard(s.lock);
        for (Room& room : s.rooms)
        {
            for (size_t i = 0; i < room.items.size(); ++i)
            {
                if (room.items[i].bytes != bytes || memcmp(room.items[i].file, file, bytes))
                    continue;
                if (room.items[i].state == Item::Waiting)
                {
                    room.items[i].state = Item::Failed;     // this thread does it
                    break;
                }
                const bool wait = room.items[i].state == Item::Reading;
                while (room.items[i].state == Item::Reading)
                    s.done.wait();
                if (room.items[i].state != Item::Ready)
                    break;
                ++(wait ? s.counts.waited : s.counts.ready);
                *picture = room.items[i].picture;
                return true;
            }
        }
        ++s.counts.own;
    }
    return read(file, bytes, [](uint32_t size) -> uint8_t* {
        if (s_own.size() < size)
            s_own.resize(size);
        return s_own.data();
    }, picture);
}

Counts counts()
{
    Store& s = store();
    pf::LockGuard guard(s.lock);
    const Counts result = s.counts;
    s.counts = Counts{};
    return result;
}

}}
