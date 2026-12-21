#ifndef PLATFORM_SHA256_H_
#define PLATFORM_SHA256_H_

#include <cstddef>
#include <cstdint>
#include <string>

namespace pf
{

std::string sha256Hex(const uint8_t* data, size_t size);

}

#endif
