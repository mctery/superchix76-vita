#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace port
{
// Unpacks raw deflate data and adds it to out. False: the data is damaged.
bool inflateRaw(const uint8_t* in, size_t size, std::vector<uint8_t>& out);
}
