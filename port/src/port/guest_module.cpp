#include "guest_module.h"
#include <lib/library.h>
#include <platform/log.h>
#include <platform/sha256.h>
#include <algorithm>
#include <cstdio>
#include <cstring>

static uint32_t u32(const std::vector<uint8_t>& b, size_t o) { uint32_t v = 0; if (o + 4 <= b.size()) memcpy(&v, &b[o], 4); return v; }
static uint32_t u16(const std::vector<uint8_t>& b, size_t o) { return u32(b, o) & 0xffff; }

bool GuestModule::load(const std::string& path, const char* sha256, uint32_t base, const char* libraryName)
{
    FILE* file = fopen(path.c_str(), "rb");
    if (!file)
    {
        pf::logError("%s not found: copy the installed game folder there", path.c_str());
        return false;
    }
    fseek(file, 0, SEEK_END);
    image.resize(size_t(ftell(file)));
    fseek(file, 0, SEEK_SET);
    const size_t read = fread(image.data(), 1, image.size(), file);
    fclose(file);
    const std::string hash = pf::sha256Hex(image.data(), read);
    if (hash != sha256)
    {
        pf::logError("%s: SHA-256 %s, the code was generated from %s", path.c_str(), hash.c_str(), sha256);
        return false;
    }
    const size_t pe = u32(image, 60), opt = pe + 24, table = opt + u16(image, pe + 20), count = u16(image, pe + 6);
    const uint32_t ownBase = u32(image, opt + 28), target = base ? base : ownBase, delta = target - ownBase;
    const auto offset = [&](uint32_t rva) -> size_t
    {
        for (size_t i = 0; i < count; ++i)
        {
            const size_t s = table + 40 * i;
            if (rva >= u32(image, s + 12) && rva < u32(image, s + 12) + std::max(u32(image, s + 8), u32(image, s + 16)))
                return u32(image, s + 20) + rva - u32(image, s + 12);
        }
        return rva;
    };
    if (delta)
    {
        size_t at = offset(u32(image, opt + 96 + 40));
        const size_t end = at + u32(image, opt + 96 + 44);
        while (at < end && u32(image, at + 4))
        {
            const uint32_t page = u32(image, at), block = u32(image, at + 4);
            for (size_t e = at + 8; e < at + block; e += 2)
            {
                if (u16(image, e) >> 12 != 3)
                    continue;
                const size_t o = offset(page + (u16(image, e) & 0xfff));
                const uint32_t value = u32(image, o) + delta;
                memcpy(&image[o], &value, 4);
            }
            at += block;
        }
    }
    sections.push_back(win32::Section{ image.data(), target, std::min<uint32_t>(u32(image, opt + 60), 0x1000) });
    for (size_t i = 0; i < count; ++i)
    {
        const size_t s = table + 40 * i;
        const uint32_t address = target + u32(image, s + 12), raw = u32(image, s + 16), size = std::max(raw, u32(image, s + 8));
        if (raw)
            sections.push_back(win32::Section{ image.data() + u32(image, s + 20), address, raw });
        sections.push_back(win32::Section{ nullptr, address, size });
        if (!memcmp(&image[s], ".rsrc", 5))
            resources = address;
    }
    if (libraryName)
    {
        win32::Library* library = new win32::Library(libraryName);      // for the life of the process
        const size_t directory = offset(u32(image, opt + 96));
        const size_t functions = offset(u32(image, directory + 28)), names = offset(u32(image, directory + 32)),
                     ordinals = offset(u32(image, directory + 36));
        const uint32_t exported = u32(image, directory + 24);
        for (uint32_t i = 0; i < exported; ++i)
            library->registerAddress(reinterpret_cast<const char*>(&image[offset(u32(image, names + 4 * i))]),
                                     target + u32(image, functions + 4 * u16(image, ordinals + 2 * i)));
        library->setEntry(target + u32(image, opt + 16), target);
        pf::logInfo("%s: %u exports at 0x%08x", libraryName, unsigned(exported), unsigned(target));
    }
    return true;
}
