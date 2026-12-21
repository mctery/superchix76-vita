#ifndef PLATFORM_TEXTURE_H_
#define PLATFORM_TEXTURE_H_

#include <cstdint>

namespace pf { namespace texture {

enum Format : uint8_t
{
    FormatNone = 0,
    FormatBC1,
    FormatBC2,
    FormatARGB8888
};

inline bool isBlock(Format format)            { return format == FormatBC1 || format == FormatBC2; }
inline uint32_t unitBytes(Format format)      { return format == FormatBC1 ? 8 : format == FormatBC2 ? 16 : 4; }

inline uint32_t levelDim(uint32_t size, uint32_t level)  { const uint32_t d = size >> level; return d ? d : 1; }
inline uint32_t levelUnits(Format format, uint32_t size, uint32_t level)
{
    const uint32_t d = levelDim(size, level);
    return isBlock(format) ? (d + 3) / 4 : d;
}

uint32_t levelBytes(Format format, uint32_t width, uint32_t height, uint32_t level);
uint32_t levelOffset(Format format, uint32_t width, uint32_t height, uint32_t level);
uint32_t chainBytes(Format format, uint32_t width, uint32_t height, uint32_t levels);
uint32_t faceStride(Format format, uint32_t width, uint32_t height, uint32_t levels);
uint32_t totalBytes(Format format, uint32_t width, uint32_t height, uint32_t levels, bool cube);
uint32_t levelPitch(Format format, uint32_t width, uint32_t level);

uint32_t swizzleIndex(uint32_t x, uint32_t y, uint32_t w, uint32_t h);

void swizzleLevel(Format format, uint32_t width, uint32_t height, uint32_t level, const void* src, uint32_t pitch,
                  void* dst);
void unswizzleLevel(Format format, uint32_t width, uint32_t height, uint32_t level, const void* src, void* dst,
                    uint32_t pitch);

void decodeLevel(Format format, uint32_t width, uint32_t height, uint32_t level, const void* src, uint32_t pitch,
                 uint32_t* rgba);

uint8_t minAlpha(Format format, uint32_t width, uint32_t height, uint32_t level, const void* src, uint32_t pitch);

}}

#endif
