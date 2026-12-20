// Toolchain + emulator check: draws a moving box and logs frame timing and file access.
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#define W 960
#define H 544
int main(void) {
    sceIoMkdir("ux0:data/sctest", 0777);
    FILE *log = fopen("ux0:data/sctest/log.txt", "w");
    if (log) { fprintf(log, "start\n"); fflush(log); }
    SceUID m = sceKernelAllocMemBlock("fb", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 8 * 1024 * 1024, NULL);
    void *base = NULL; sceKernelGetMemBlockBase(m, &base);
    uint32_t *fb[2] = { base, (uint32_t *)base + W * H };
    if (log) { fprintf(log, "cdram block %x base %p\n", m, base); fflush(log); }
    uint64_t t0 = sceKernelGetProcessTimeWide(); double x87ish = 0;
    for (int f = 0; f < 600; f++) {
        uint32_t *p = fb[f & 1]; int bx = (f * 6) % (W - 120);
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++)
            p[y * W + x] = (x >= bx && x < bx + 120 && y > 212 && y < 332) ? 0xff30c0ff : 0xff000000 | (y / 3 << 16) | (x / 5);
        x87ish += sin(f * 0.01);
        SceDisplayFrameBuf d = { sizeof d, p, W, SCE_DISPLAY_PIXELFORMAT_A8B8G8R8, W, H };
        sceDisplaySetFrameBuf(&d, SCE_DISPLAY_SETBUF_NEXTFRAME); sceDisplayWaitVblankStart();
        SceCtrlData c; sceCtrlPeekBufferPositive(0, &c, 1); if (c.buttons & SCE_CTRL_START) break;
        if (log && f % 60 == 59) { fprintf(log, "frame %d avg fps %.1f math %.4f\n", f + 1, (f + 1) * 1e6 / (sceKernelGetProcessTimeWide() - t0), x87ish); fflush(log); }
    }
    if (log) { fprintf(log, "done\n"); fclose(log); }
    sceKernelExitProcess(0); return 0;
}
