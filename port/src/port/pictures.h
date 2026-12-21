#pragma once
#include <cstdint>

namespace port { namespace pictures
{

struct Picture
{
    uint32_t width, height;
    const uint8_t* pixels;
};

enum Set { Kept, Track, SetCount };

void start();

void pause(bool paused);

void expect(Set set, const uint8_t* file, uint32_t bytes);

void clear(Set set);

bool get(const uint8_t* file, uint32_t bytes, Picture* picture);

struct Counts { uint32_t ready, waited, own; };
Counts counts();

}}
