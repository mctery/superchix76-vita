#ifndef PLATFORM_IME_H_
#define PLATFORM_IME_H_

#include <cstddef>
#include <cstdint>

struct SceGxmSyncObject;

namespace pf { namespace ime {

const uint32_t MaxTextLength = 255;
const uint32_t MaxTitleLength = 128;

enum Result
{
    ResultNone,
    ResultPending,
    ResultConfirmed,
    ResultCancelled,
    ResultFailed
};

bool requestOpen(const char16_t* title, const char16_t* text, uint32_t maxLength);
void requestClose();
Result takeResult(char* text, size_t size);

bool pending();
bool prepareFrame();
void drawFrame(void* colorSurface, uint32_t width, uint32_t height, uint32_t stride, SceGxmSyncObject* displaySync);
void shutdown();

}}

#endif
