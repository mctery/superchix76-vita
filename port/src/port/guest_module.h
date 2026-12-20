#ifndef PORT_GUEST_MODULE_H_
#define PORT_GUEST_MODULE_H_
#include <lib/memmap.h>
#include <memory>
#include <string>
#include <vector>

// A Windows binary of the game read from the user's files: its sections at their guest addresses. A DLL is moved to
// base with its own relocations, as the Windows loader does, and its exports become a win32::Library.
struct GuestModule
{
    std::vector<uint8_t>        image;
    std::vector<win32::Section> sections;
    uint32_t                    resources = 0;

    // The file must have the SHA-256 the code was generated from. base 0: the file's own.
    bool load(const std::string& path, const char* sha256, uint32_t base, const char* libraryName);
};
#endif
