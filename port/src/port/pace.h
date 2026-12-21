#ifndef PORT_PACE_H_
#define PORT_PACE_H_

#include <cstdint>

namespace port { namespace pace {

uint32_t showAt();
void wait();
void waited(uint32_t us);
void stop();

struct Report
{
    uint32_t pictures;
    uint32_t averageUs, longestUs;
    uint32_t delayed;
    uint32_t caughtUp;
};
Report report();

}}

#endif
