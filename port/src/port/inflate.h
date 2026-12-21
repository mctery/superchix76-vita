#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace port
{
bool inflateRaw(const uint8_t* in, size_t size, std::vector<uint8_t>& out);
}
