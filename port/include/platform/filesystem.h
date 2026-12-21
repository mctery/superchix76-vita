#ifndef PLATFORM_FILESYSTEM_H_
#define PLATFORM_FILESYSTEM_H_

#include <cstdint>
#include <string>

namespace pf
{

std::string resolveCase(const std::string& root, const std::string& path);

bool diskSpace(const std::string& folder, uint64_t* total, uint64_t* free);

}

#endif
