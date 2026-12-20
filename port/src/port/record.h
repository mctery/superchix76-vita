#ifndef PORT_RECORD_H_
#define PORT_RECORD_H_

#include <cstdint>

namespace port
{

// record.cpp, for tests: a clock that does not depend on the speed of the machine, and a record of every picture.
bool recording();
uint64_t clockUs();         // the game's clock: the process clock unless recording
void recordDraw(const float* vertices, uint32_t count, uint32_t stride, uint32_t type, uint32_t textures, const uint16_t* indices, uint32_t indexCount);
void recordCall(uint32_t value);     // the draws in the order they go to the GPU
void recordPixels(const uint8_t* pixels, uint32_t bytes);   // what goes into a texture
void recordPicture();
void recordHidden();        // a picture that nobody sees
void recordTime(uint32_t us);       // the game's thread needed this for the last picture
void recordEnd();
void countPicture();        // snapshot.cpp
void snapshot(uint32_t state);

}

#endif
