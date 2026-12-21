#pragma once
#include <cstdint>
#include <string>

namespace port { namespace preload
{

void start(const std::string& folder);

bool find(const std::string& path, const uint8_t** bytes, uint32_t* size);

void drop(const std::string& path);

void follow(uint32_t state);

}}
