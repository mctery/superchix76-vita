// Tests only: record=<name> in sc76.cfg makes a run repeatable and writes what the game computed for every picture to
// <name>.bin in the data folder, so that two builds of the translated code can be compared (../scripts/compare.py).
//
// <name>.us has the time each picture took the game's thread on the machine it ran on, to find the heavy ones.
//
// Repeatable means that the game's clock does not follow the real one: on the main thread it goes on by a small step each time
// it is read and by 20 ms with each picture. The test script (input.cpp) runs on the same clock.
#include "record.h"

#include <lib/guest.h>
#include <platform/config.h>
#include <platform/log.h>
#include <platform/time.h>
#include <psp2/kernel/threadmgr.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace port
{

namespace
{

struct Record
{
    uint32_t    state, clock, draws, vertices, indices;
    float       cars[8][6];             // position, velocity
    float       ahead[3], steer;        // of the first car
    uint32_t    calls;
    double      sums[8];                // of all vertices: x, y, z, 1/w, two texture coordinates; diffuse, specular
};

int                 s_on = -1;
SceUID              s_thread;
uint64_t            s_us = 1000000;
Record              s_record;
std::vector<Record> s_records;
std::vector<uint32_t> s_times;
std::string         s_name;

x86::reg32 word(x86::reg32 address) { x86::reg32 v; memcpy(&v, win32::g_guestBase + address, 4); return v; }

}

bool recording()
{
    if (s_on < 0)
    {
        s_name = pf::Config::getString("record", "");
        s_on = !s_name.empty();
        s_thread = sceKernelGetThreadId();
        if (s_on)
            s_records.reserve(8192), s_times.reserve(8192);
    }
    return s_on > 0;
}

uint64_t clockUs()
{
    if (!recording())
        return pf::ticksUs();
    if (sceKernelGetThreadId() == s_thread)
        s_us += 50;
    return s_us;
}

// All corners of all triangles in their order, so it does not matter how triangles share vertices.
void recordDraw(const float* vertices, uint32_t count, uint32_t stride, uint32_t type, uint32_t textures, const uint16_t* indices, uint32_t indexCount)
{
    static const bool s_timing = pf::Config::getInt("snapshot", 0) != 0;    // the cost of a picture is asked for: without this
    if (s_timing)
        return;
    const uint32_t corners = indexCount ? indexCount : count, triangles = type == 1 ? corners / 3 : corners - 2;
    ++s_record.draws;
    s_record.vertices += triangles * 3;
    s_record.indices = s_record.indices * 31 + triangles;
    for (uint32_t t = 0; t < triangles; ++t)
        for (uint32_t c = 0; c < 3; ++c)
        {
            const uint32_t first = type == 1 ? t * 3 : t, at = type == 3 && !c ? 0 : first + (type == 2 && (t & 1) && c ? 3 - c : c);
            const float* v = vertices + (indexCount ? indices[at] : at) * stride;
            for (int k = 0; k < 4; ++k)
                s_record.sums[k] += double(v[k]);
            for (int k = 0; k < 2; ++k)
            {
                uint32_t colour;
                memcpy(&colour, v + 4 + k, 4);
                s_record.sums[6 + k] += (colour & 0xff) + (colour >> 8 & 0xff) + (colour >> 16 & 0xff) + (colour >> 24);
                if (textures)
                    s_record.sums[4 + k] += double(v[6 + k]);
            }
        }
}

void recordCall(uint32_t value) { s_record.calls = s_record.calls * 31 + value; }

void recordPixels(const uint8_t* pixels, uint32_t bytes)
{
    uint32_t hash = 2166136261u;
    for (uint32_t i = 0; i < bytes; ++i)
        hash = (hash ^ pixels[i]) * 16777619u;
    recordCall(hash);
}

void recordPicture()
{
    const x86::reg32 Cars = 0x4dd124, CarMatrix = 0x46e0, CarVelocity = 0x1090, CarSteering = 0x469c;
    s_us += 20000;
    countPicture();
    s_record.state = word(0x4db274);
    s_record.clock = uint32_t(s_us / 1000);
    if (s_record.state >= 0xd && s_record.state <= 0x13)
        for (x86::reg32 i = 0; i < 8; ++i)
            if (const x86::reg32 car = word(Cars + 4 * i))
                if (const x86::reg32 matrix = word(car + CarMatrix))
                {
                    memcpy(s_record.cars[i], win32::g_guestBase + matrix + 0x24, 12);
                    memcpy(s_record.cars[i] + 3, win32::g_guestBase + car + CarVelocity, 12);
                    if (!i)
                    {
                        memcpy(s_record.ahead, win32::g_guestBase + matrix + 0x18, 12);
                        memcpy(&s_record.steer, win32::g_guestBase + car + CarSteering, 4);
                    }
                }
    if (s_records.size() < s_records.capacity())
        s_records.push_back(s_record);
    memset(&s_record, 0, sizeof(s_record));
}

void recordHidden() { s_us += 20000; }

void recordTime(uint32_t us)
{
    if (s_times.size() < s_records.size())
        s_times.push_back(us);
}

void recordEnd()
{
    if (!recording() || s_records.empty())
        return;
    if (FILE* file = fopen(("ux0:data/SuperChix76/" + s_name + ".bin").c_str(), "wb"))
    {
        fwrite(s_records.data(), sizeof(Record), s_records.size(), file);
        fclose(file);
    }
    if (FILE* file = fopen(("ux0:data/SuperChix76/" + s_name + ".us").c_str(), "wb"))
    {
        fwrite(s_times.data(), sizeof(uint32_t), s_times.size(), file);
        fclose(file);
    }
    pf::logInfo("record: %u pictures of %u bytes", unsigned(s_records.size()), unsigned(sizeof(Record)));
    s_records.clear();
}

}
