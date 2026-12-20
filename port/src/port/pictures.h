#pragma once
// The game's JPEG pictures, read with libjpeg-turbo: the same pixels, to the last bit, as the game's own d5use.dll makes, which
// holds an older release of that library. Most of the time a track or the menu needs to load goes into these pictures, so helper
// threads on the other cores read them before the game asks for them.
#include <cstdint>

namespace port { namespace pictures
{

struct Picture
{
    uint32_t width, height;
    const uint8_t* pixels;          // red, green, blue; rows from top to bottom without gaps
};

// What is read ahead stays in memory: the pictures of the menu and those that every race needs for good, those of one track
// until another track is chosen.
enum Set { Kept, Track, SetCount };

// Once, before anything is expected: gets the memory and starts the helpers.
void start();

// During a race the helpers do not begin another picture.
void pause(bool paused);

// The game will ask for this file. The bytes have to stay where they are.
void expect(Set set, const uint8_t* file, uint32_t bytes);

// The game's thread: forgets a set.
void clear(Set set);

// The game's thread: the picture in this JPEG file, read ahead or read now. It stays until the next call. False when the file
// is damaged or of a kind that d5use.dll has to look at.
bool get(const uint8_t* file, uint32_t bytes, Picture* picture);

// How many pictures the game got since the last call: read ahead, by a helper while the game waited, by the game's own thread.
struct Counts { uint32_t ready, waited, own; };
Counts counts();

}}
