// Tests only: snapshot=<picture> in sc76.cfg (with record=<name>) writes the memory and the registers of the main thread to
// snap.bin when that many pictures have been made. ../scripts/replay.py runs the code from there on a computer and counts the
// instructions of one picture, which the emulator cannot tell. snapshot_state=<n> does the same when the game's main loop first
// comes by in that state (6: a track is about to be loaded; ../scripts/loadtime.py).
#include "record.h"

#include <lib/guest.h>
#include <platform/config.h>
#include <platform/log.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <algorithm>
#include <cstdlib>
#include <cstring>

extern "C" char __executable_start[];

namespace port
{

namespace
{

// Like setjmp: returns 0; the replay starts behind the call with 1.
__attribute__((naked, noinline)) uint32_t saveRegisters(uint32_t*)
{
    asm("stmia r0!, {r4-r11}\n"
        "str sp, [r0], #4\n"
        "str lr, [r0], #4\n"
        "vstmia r0!, {d8-d15}\n"
        "vmrs r1, fpscr\n"
        "str r1, [r0], #4\n"
        "mrc p15, 0, r1, c13, c0, 3\n"
        "str r1, [r0], #4\n"
        "mov r0, #0\n"
        "bx lr");
}

struct Header { uint32_t registers[28], thread, marker; } s_header;      // r4-r11, sp, lr, d8-d15, fpscr, tls

// Without the C library's files: they take memory from the heap that is being written.
void write(SceUID file, uint32_t address, uint32_t size)
{
    const uint32_t Chunk = 0x4000;
    static uint8_t s_zero[Chunk];
    for (uint32_t end = address + size; address < end; address += Chunk)
    {
        const uint32_t head[2] = { address, std::min(Chunk, end - address) };
        const void* data = reinterpret_cast<const void*>(uintptr_t(address));
        if (!memcmp(data, s_zero, head[1]))
            continue;
        sceIoWrite(file, head, sizeof(head));
        sceIoWrite(file, data, head[1]);
    }
}

uint32_t s_pictures;

}

void countPicture() { ++s_pictures; }

void snapshot(uint32_t state)
{
    static int s_at = -1, s_state = 0;
    if (s_at < 0)
    {
        s_at = pf::Config::getInt("snapshot", 0);
        s_state = pf::Config::getInt("snapshot_state", 0);
    }
    if (!(s_at && int(s_pictures) >= s_at) && !(s_state && s_state == int(state)))
        return;
    s_at = s_state = 0;
    s_header.thread = sceKernelGetThreadId();
    s_header.marker = uint32_t(uintptr_t(&snapshot));
    void* heap = malloc(64);
    const SceUID file = sceIoOpen("ux0:data/SuperChix76/snap.bin", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
    // Code, data, the C library's heap, the guest's memory, this thread's stack.
    const void* const inside[5] = { __executable_start, &s_header, heap, win32::g_guestBase + 0x400000, __builtin_frame_address(0) };
    SceKernelMemBlockInfo info[5];
    memset(info, 0, sizeof(info));
    for (int i = 0; i < 5; ++i)
    {
        info[i].size = sizeof(info[i]);
        if (sceKernelGetMemBlockInfoByAddr(const_cast<void*>(inside[i]), &info[i]) < 0)
            info[i].mappedSize = 0;
        pf::logInfo("snapshot: %08x, %u bytes", unsigned(uintptr_t(info[i].mappedBase)), unsigned(info[i].mappedSize));
    }
    free(heap);
    if (file < 0 || saveRegisters(s_header.registers))
        return;
    sceIoWrite(file, &s_header, sizeof(s_header));
    for (const SceKernelMemBlockInfo& block : info)
        write(file, uint32_t(uintptr_t(block.mappedBase)), block.mappedSize);
    sceIoClose(file);
    pf::logInfo("snapshot: written after picture %u", unsigned(s_pictures));
}

}
