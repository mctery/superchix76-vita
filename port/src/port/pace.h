#ifndef PORT_PACE_H_
#define PORT_PACE_H_

#include <cstdint>

// The rhythm of the pictures: one for every period of the display, 59.94 a second (40 with rhythm=40).
namespace port { namespace pace {

// The vertical blank (sceDisplayGetVcount) at which the picture that is being made appears. Begins a new rhythm if there is none.
uint32_t showAt();
// The picture is handed over: returns when it is time to begin the next one.
void wait();
// The game's thread had to wait for the GPU for so long: this is none of the time it needed for the picture.
void waited(uint32_t us);
// The rhythm ends, for example when a track is loaded. The next picture begins a new one.
void stop();

struct Report
{
    uint32_t pictures;
    uint32_t averageUs, longestUs;      // the game's thread needed this for a picture
    uint32_t delayed;                   // times the game was so late that a picture had to stay for longer
    uint32_t caughtUp;                  // times the display caught up after pictures had been late
};
Report report();                        // since the last call

}}

#endif
