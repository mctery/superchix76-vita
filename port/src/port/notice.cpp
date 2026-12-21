// A message on the Vita's screen, until a button is pressed: what the player has to know when the game cannot show it, such as
// missing files, or a message box of the game ("Please insert CD"). Also the progress of the install from the CD.
#include <platform/log.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <cstdint>
#include <cstring>
#include <string>

#include "notice_font.h"

namespace port
{

namespace
{

const int Width = 960, Height = 544, Margin = 70;
const uint32_t Back = 0xff4a2010, Bar = 0xff2822ce, Title = 0xff28b0fa, Text = 0xfff5fafa, Hint = 0xffb0a8a0;     // ABGR

int letterWidth(char c) { return FontWidths[(c < 32 || c > 126 ? '?' : c) - 32]; }

int width(const std::string& s)
{
    int sum = 0;
    for (char c : s)
        sum += letterWidth(c);
    return sum;
}

uint32_t blend(uint32_t under, uint32_t over, int amount)       // amount 0 to 15
{
    uint32_t out = 0xff000000;
    for (int shift = 0; shift < 24; shift += 8)
    {
        const int a = (under >> shift) & 255, b = (over >> shift) & 255;
        out |= uint32_t(a + (b - a) * amount / 15) << shift;
    }
    return out;
}

void line(uint32_t* pixels, int x, int y, const std::string& s, uint32_t colour)
{
    for (char c : s)
    {
        const int i = (c < 32 || c > 126 ? '?' : c) - 32, w = FontWidths[i], stride = (w + 1) / 2;
        for (int row = 0; row < FontHeight && y + row < Height; ++row)
            for (int column = 0; column < w && x + column < Width; ++column)
            {
                const unsigned char pair = FontPixels[FontOffsets[i] + row * stride + column / 2];
                uint32_t& pixel = pixels[(y + row) * Width + x + column];
                pixel = blend(pixel, colour, column & 1 ? pair >> 4 : pair & 15);
            }
        x += w;
    }
}

// Writes the text in lines no wider than the screen; returns the height below it.
int paragraph(uint32_t* pixels, int y, const std::string& text, uint32_t colour)
{
    std::string current;
    const auto flush = [&] { line(pixels, Margin, y, current, colour); y += FontHeight + 4; current.clear(); };
    for (size_t at = 0; at < text.size(); )
    {
        if (text[at] == '\n' || text[at] == '\r')
        {
            if (text[at] == '\n')
                flush();
            ++at;
            continue;
        }
        size_t end = at;
        while (end < text.size() && text[end] == ' ')
            ++end;
        while (end < text.size() && !strchr(" \r\n", text[end]))
            ++end;
        const std::string word = text.substr(at, end - at);
        if (!current.empty() && width(current + word) > Width - 2 * Margin)
            flush();
        current += current.empty() ? word.substr(std::min(word.find_first_not_of(' '), word.size())) : word;
        at = end;
    }
    if (!current.empty())
        flush();
    return y;
}

bool pressed()
{
    SceCtrlData pad;
    memset(&pad, 0, sizeof(pad));
    return sceCtrlPeekBufferPositive(0, &pad, 1) > 0
        && (pad.buttons & (SCE_CTRL_CROSS | SCE_CTRL_CIRCLE | SCE_CTRL_SQUARE | SCE_CTRL_TRIANGLE | SCE_CTRL_START));
}

}

namespace
{

// A picture of the screen's size in memory the display can show. False: there is none.
bool allocate(SceUID* block, uint32_t** pixels)
{
    const SceSize size = (Width * Height * 4 + 0x3ffff) & ~0x3ffff;
    *block = sceKernelAllocMemBlock("notice", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, size, nullptr);
    if (*block < 0)
        *block = sceKernelAllocMemBlock("notice", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, (size + 0xfffff) & ~0xfffff, nullptr);
    void* base = nullptr;
    if (*block < 0 || sceKernelGetMemBlockBase(*block, &base) < 0)
    {
        pf::logError("notice: no memory for the picture: 0x%08x", *block);
        return false;
    }
    *pixels = static_cast<uint32_t*>(base);
    return true;
}

void draw(uint32_t* pixels, const std::string& title, const std::string& text, const char* hint)
{
    for (int i = 0; i < Width * Height; ++i)
        pixels[i] = Back;
    for (int i = 100 * Width; i < 106 * Width; ++i)
        pixels[i] = Bar;
    line(pixels, Margin, 54, title, Title);
    paragraph(pixels, 136, text, Text);
    if (hint)
        line(pixels, Margin, Height - 70, hint, Hint);
}

void show(uint32_t* pixels)
{
    SceDisplayFrameBuf picture;
    memset(&picture, 0, sizeof(picture));
    picture.size = sizeof(picture);
    picture.base = pixels;
    picture.pitch = Width;
    picture.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    picture.width = Width;
    picture.height = Height;
    sceDisplaySetFrameBuf(&picture, SCE_DISPLAY_SETBUF_NEXTFRAME);
}

SceUID s_statusBlock = -1;
uint32_t* s_statusPixels = nullptr;

}

void notice(const std::string& title, const std::string& text)
{
    pf::logInfo("notice: %s: %s", title.c_str(), text.c_str());
    SceUID block;
    uint32_t* pixels;
    if (!allocate(&block, &pixels))
        return;
    draw(pixels, title, text, "Press X to go on");

    SceDisplayFrameBuf before;
    memset(&before, 0, sizeof(before));
    before.size = sizeof(before);
    const bool restore = sceDisplayGetFrameBuf(&before, SCE_DISPLAY_SETBUF_NEXTFRAME) >= 0 && before.base;
    for (int step = 0; step < 3; ++step)        // let go, press, let go
        do
        {
            show(pixels);
            sceKernelDelayThread(30 * 1000);
        }
        while (pressed() != (step == 1));
    sceDisplaySetFrameBuf(restore ? &before : nullptr, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    sceDisplayWaitVblankStart();
    sceKernelFreeMemBlock(block);
}

// A message that stays on the screen while the program works, such as the progress of the install, until the game shows its
// first picture. Its memory (2 MB) stays taken: Vita3K crashes when a picture the display showed is freed, even after the display
// was told to show none.
void status(const std::string& title, const std::string& text)
{
    if (!s_statusPixels && !allocate(&s_statusBlock, &s_statusPixels))
    {
        s_statusPixels = nullptr;
        return;
    }
    draw(s_statusPixels, title, text, nullptr);
    show(s_statusPixels);
}

// pf::fatal calls this before it ends the program.
void showFatal(const char* message)
{
    notice("SuperChix '76 stopped", std::string(message) + "\n\nMore about it is in ux0:data/SuperChix76/sc76.log.");
}

}
