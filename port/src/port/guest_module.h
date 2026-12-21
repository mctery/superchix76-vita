#ifndef PORT_GUEST_MODULE_H_
#define PORT_GUEST_MODULE_H_
#include <lib/memmap.h>
#include <memory>
#include <string>
#include <vector>

struct GuestModule
{
    std::vector<uint8_t>        image;
    std::vector<win32::Section> sections;
    uint32_t                    resources = 0;

    bool load(const std::string& path, const char* sha256, uint32_t base, const char* libraryName);
};
#endif
