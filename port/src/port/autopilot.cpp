// Tests only: drives the player's car along the middle of the road, for the "drive on" command of the input scripts
// (input.cpp), so a run can reach the finish of a race without anybody at the pad. It reads the game's own road table and
// answers with the positions of the controls; it changes nothing in the game.
#include <lib/guest.h>
#include <platform/log.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace win32
{

namespace
{

const x86::reg32 Cars = 0x4dd124, CarCount = 8, PlayerNumber = 0x4db2a0;        // car pointers; a car starts with its number
const x86::reg32 CarMatrix = 0x46e0;                                            // in a car: rows right, up, ahead, position
const x86::reg32 CarVelocity = 0x1090;                                          // in a car
const x86::reg32 RoadLength = 0x4dd3d8, Road = 0x4dd3dc, PieceSize = 0x118;     // pieces along the middle: position, direction

x86::reg32 word(x86::reg32 address) { x86::reg32 v; memcpy(&v, g_guestBase + address, 4); return v; }
float number(x86::reg32 address) { float v; memcpy(&v, g_guestBase + address, 4); return v; }

struct Point { float x, z; };
Point point(x86::reg32 address) { return Point{ number(address), number(address + 8) }; }

int         s_piece = -1;           // the piece the car is on
Point       s_last = {};
uint32_t    s_lastMs = 0, s_slowMs = 0, s_facingMs = 0, s_reverseMs = 0, s_logMs = 0;
int         s_stuck = 0;            // how often in a row
float       s_speed = 0;            // units per second

float turn(const Point& from, const Point& to)      // angle between two directions, positive to the right
{
    return std::atan2(from.x * to.z - from.z * to.x, from.x * to.x + from.z * to.z);
}

}

// steer: -1 left to 1 right. gas: 1 accelerate, 0 roll, -1 brake or reverse. fast: help the engine and the brakes of the
// car along, so that a test can win a race.
bool autopilot(uint32_t now, bool fast, float& steer, float& gas)
{
    const int length = int(word(RoadLength)) - 1;       // the last piece is the second one again
    const x86::reg32 road = word(Road);
    x86::reg32 car = 0;
    for (x86::reg32 i = 0; i < CarCount && !car; ++i)
    {
        const x86::reg32 candidate = word(Cars + 4 * i);
        if (candidate && word(candidate) == word(PlayerNumber))
            car = candidate;
    }
    if (!car || !road || length < 8 || !word(car + CarMatrix))
        return false;
    const x86::reg32 matrix = word(car + CarMatrix);
    const Point at = point(matrix + 0x24), ahead = point(matrix + 0x18);
    const auto piece = [&](int i) { return point(road + PieceSize * x86::reg32((i % length + length) % length)); };
    const auto distance = [](const Point& a, const Point& b) { return std::hypot(a.x - b.x, a.z - b.z); };

    if (s_piece >= length || s_piece < 0 || distance(piece(s_piece), at) > 60.0f)
        s_piece = -1;
    int best = std::max(s_piece, 0);
    const int from = s_piece < 0 ? 0 : s_piece - 20, to = s_piece < 0 ? length : s_piece + 60;
    for (int i = from; i < to; ++i)
        if (distance(piece(i), at) < distance(piece(best), at))
            best = (i % length + length) % length;
    s_piece = best;

    float dt = 0.0f;
    if (s_lastMs && now > s_lastMs)
    {
        dt = float(now - s_lastMs) / 1000.0f;
        if (dt < 0.02f)
            return true;                                // keep the last answer
        s_speed += (distance(at, s_last) / dt - s_speed) * std::min(1.0f, dt * 6.0f);
    }
    s_last = at;
    s_lastMs = now;

    const float gap = std::max(0.5f, distance(piece(best), piece(best + 10)) / 10.0f);
    const auto aheadBy = [&](float metres) { return best + std::max(2, int(metres / gap)); };
    const Point target = piece(aheadBy(8.0f + 0.55f * s_speed));
    const float error = turn(ahead, Point{ target.x - at.x, target.z - at.z });
    steer = std::max(-1.0f, std::min(1.0f, error * 2.2f));

    // The sharper the road bends within the stopping distance, the slower.
    const int here = aheadBy(4.0f), far = aheadBy(12.0f + 1.5f * s_speed);
    const Point a = piece(here), b = piece(here + 3), c = piece(far), d = piece(far + 3);
    const float bend = std::fabs(turn(Point{ b.x - a.x, b.z - a.z }, Point{ d.x - c.x, d.z - c.z }));
    float wanted = std::max(fast ? 17.0f : 13.0f, (fast ? 76.0f : 62.0f) - 38.0f * bend);
    if (std::fabs(error) > 1.0f)
        wanted = 8.0f;                                  // facing elsewhere: turn round slowly
    gas = s_speed > wanted + 6.0f ? -1.0f : s_speed > wanted + 2.0f ? 0.0f : 1.0f;

    if (fast && s_speed > 12.0f && dt < 0.2f)
    {
        float velocity[3];
        memcpy(velocity, g_guestBase + car + CarVelocity, sizeof(velocity));
        if (gas > 0.0f && std::fabs(error) < 0.35f)
            velocity[0] += ahead.x * 9.0f * dt, velocity[2] += ahead.z * 9.0f * dt;
        else if (gas < 0.0f)
            velocity[0] *= 1.0f - 0.35f * dt, velocity[2] *= 1.0f - 0.35f * dt;
        memcpy(g_guestBase + car + CarVelocity, velocity, sizeof(velocity));
    }

    if (std::fabs(error) < 1.2f)
        s_facingMs = now;
    if (s_speed > 2.0f && now - s_facingMs < 5000)      // not standing, and not circling round the target either
        s_slowMs = now;
    if (now - s_slowMs > 2500 && now > s_reverseMs)     // stuck: back out with the wheel the other way, farther each time
    {
        s_stuck = now - s_reverseMs < 9000 ? s_stuck + 1 : 0;
        s_reverseMs = now + 1800 + 900 * std::min(s_stuck, 6);
        s_slowMs = s_facingMs = s_reverseMs;
    }
    if (now < s_reverseMs)
    {
        gas = -1.0f;
        steer = s_stuck % 3 == 2 ? 0.0f : error > 0.0f ? -1.0f : 1.0f;
    }
    if (now - s_logMs > 5000)
    {
        s_logMs = now;
        pf::logInfo("autopilot: piece %d of %d, speed %.0f, off the middle %.1f, heading error %.2f", best, length, s_speed,
                    distance(piece(best), at), error);
    }
    return true;
}

}
