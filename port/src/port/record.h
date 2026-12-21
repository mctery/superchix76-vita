#ifndef PORT_RECORD_H_
#define PORT_RECORD_H_

#include <cstdint>

namespace port
{

bool recording();
uint64_t clockUs();
void recordDraw(const float* vertices, uint32_t count, uint32_t stride, uint32_t type, uint32_t textures, const uint16_t* indices, uint32_t indexCount);
void recordCall(uint32_t value);
void recordPixels(const uint8_t* pixels, uint32_t bytes);
void recordPicture();
void recordHidden();
void recordTime(uint32_t us);
void recordEnd();
void countPicture();
void snapshot(uint32_t state);

}

#endif
