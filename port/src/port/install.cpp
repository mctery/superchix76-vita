// The game from the user's CD image: the CD holds an InstallShield 6 setup (apps/data1.hdr, data1.cab, data2.cab), and this does
// what that setup does on a PC for the files the port needs (install_files.h, made by scripts/install_list.py). The format is the
// one scripts/iscab6.py reads: a file can be compressed in chunks of raw deflate, obfuscated, continued in the next cabinet, or
// stored once for several names.
#include "install.h"
#include "inflate.h"
#include "install_files.h"

#include <platform/log.h>
#include <platform/sha256.h>
#include <winapi/extra.h>
#include <psp2/kernel/processmgr.h>
#include <sys/stat.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace port
{

void status(const std::string& title, const std::string& text);     // notice.cpp

namespace
{

const size_t EntrySize = 0x57;

class Cabinets
{
public:
    bool open()
    {
        if (!win32::disc::readFile("apps/data1.hdr", m_header) || m_header.size() < 0x40 || memcmp(m_header.data(), "ISc(", 4) != 0
            || ((u32(m_header, 4) >> 12) & 15) != 6)
            return false;
        const uint32_t descriptor = u32(m_header, 12);
        const uint32_t table = descriptor + u32(m_header, descriptor + 0x0c);
        m_files = u32(m_header, descriptor + 0x28);
        m_entries = table + u32(m_header, descriptor + 0x2c);
        return m_entries + uint64_t(m_files) * EntrySize <= m_header.size();
    }

    bool extract(uint32_t index, uint32_t size, std::vector<uint8_t>& out)
    {
        if (index >= m_files)
            return false;
        uint32_t stored = index;
        for (int hops = 0; entry(stored)[84] & 1; ++hops)         // a copy of another file: follow the link
        {
            stored = le32(entry(stored) + 76);
            if (hops > 16 || stored >= m_files)
                return false;
        }
        const uint8_t* e = entry(stored);
        const uint16_t flags = uint16_t(e[0] | e[1] << 8), first = uint16_t(e[85] | e[86] << 8);
        const uint32_t expanded = le32(e + 2), compressed = le32(e + 10), offset = le32(e + 18);
        if (expanded != size)
            return false;
        const uint32_t need = flags & 4 ? compressed : expanded;
        std::vector<uint8_t> packed;
        packed.reserve(need);
        for (uint32_t number = first, at = offset; packed.size() < need; ++number)
        {
            const std::vector<uint8_t>* cabinet = volume(number);
            if (!cabinet || cabinet->size() < 80)
                return false;
            const uint32_t firstFile = u32(*cabinet, 28), lastFile = u32(*cabinet, 32), firstOffset = u32(*cabinet, 36);
            const uint32_t lastOffset = u32(*cabinet, 60), lastCompressed = u32(*cabinet, 76);
            if (number != first)
                at = lastFile == stored ? lastOffset : firstFile == stored ? firstOffset : 0x200;
            if (at >= cabinet->size())
                return false;
            uint32_t take = std::min<uint32_t>(need - packed.size(), uint32_t(cabinet->size()) - at);
            if (number == first && lastFile == stored && lastCompressed && lastOffset == offset)
                take = std::min(take, lastCompressed);
            packed.insert(packed.end(), cabinet->begin() + at, cabinet->begin() + at + take);
        }
        if (flags & 2)
            for (size_t k = 0; k < packed.size(); ++k)
            {
                const uint8_t x = packed[k] ^ 0xd5;
                packed[k] = uint8_t(uint8_t(x >> 2 | x << 6) - k % 0x47);
            }
        out.clear();
        if (!(flags & 4))
        {
            out.swap(packed);
            return true;
        }
        out.reserve(expanded);
        for (size_t at = 0; at + 2 <= packed.size(); )
        {
            const uint32_t length = packed[at] | packed[at + 1] << 8;
            at += 2;
            if (at + length > packed.size() || !inflateRaw(packed.data() + at, length, out))
                return false;
            at += length;
        }
        return out.size() == expanded;
    }

private:
    static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }
    static uint32_t u32(const std::vector<uint8_t>& b, size_t at) { return at + 4 <= b.size() ? le32(&b[at]) : 0; }

    const uint8_t* entry(uint32_t index) const { return &m_header[m_entries + size_t(index) * EntrySize]; }

    const std::vector<uint8_t>* volume(uint32_t number)
    {
        if (number == 0 || number > 9)
            return nullptr;
        if (m_volumes.size() <= number)
            m_volumes.resize(number + 1);
        if (!m_volumes[number])
        {
            m_volumes[number].reset(new std::vector<uint8_t>);
            char name[32];
            snprintf(name, sizeof(name), "apps/data%u.cab", unsigned(number));
            if (!win32::disc::readFile(name, *m_volumes[number]))
                m_volumes[number]->clear();
        }
        return m_volumes[number]->empty() ? nullptr : m_volumes[number].get();
    }

    std::vector<uint8_t> m_header;
    std::vector<std::unique_ptr<std::vector<uint8_t>>> m_volumes;
    uint32_t m_files = 0, m_entries = 0;
};

void makeFolders(const std::string& folder, const std::string& path)
{
    for (size_t at = path.find('/'); at != std::string::npos; at = path.find('/', at + 1))
        mkdir((folder + "/" + path.substr(0, at)).c_str(), 0777);
}

bool keep(const std::string& host, const InstallFile& file)
{
    struct stat status;
    if (stat(host.c_str(), &status) != 0)
        return false;
    // The saves and options of the player, whatever their size.
    return uint32_t(status.st_size) == file.size || strcmp(file.path, "gameprgs.bin") == 0 || strcmp(file.path, "hcgs.ini") == 0;
}

}

bool installFromDisc(const std::string& folder)
{
    const uint32_t start = sceKernelGetProcessTimeLow();
    const size_t count = sizeof(InstallFiles) / sizeof(InstallFiles[0]);
    const std::string title = "Installing SuperChix '76";
    const auto show = [&](size_t done)
    {
        status(title, "The game is installed from your CD image. This happens only at the first start.\n\n" + std::to_string(done) + " of "
               + std::to_string(count) + " files");
    };
    show(0);
    pf::logInfo("install: from the CD image %s", win32::disc::imagePath().c_str());
    Cabinets cabinets;
    if (!cabinets.open())
    {
        pf::logError("install: the CD image has no InstallShield 6 setup in apps/");
        return false;
    }
    std::vector<uint8_t> data;
    size_t written = 0, kept = 0;
    uint64_t bytes = 0;
    for (size_t i = 0; i < count; ++i)
    {
        const InstallFile& file = InstallFiles[i];
        const std::string host = folder + "/" + file.path;
        if (i % 25 == 0)
            show(i);
        if (keep(host, file))
        {
            ++kept;
            continue;
        }
        if (!cabinets.extract(file.index, file.size, data) || pf::sha256Hex(data.data(), data.size()) != file.sha256)
        {
            pf::logError("install: %s (file %u of the setup) is not on this CD or damaged", file.path, file.index);
            return false;
        }
        makeFolders(folder, file.path);
        const std::string part = host + ".part";
        FILE* out = fopen(part.c_str(), "wb");
        bool good = out && fwrite(data.data(), 1, data.size(), out) == data.size();
        good = out && fclose(out) == 0 && good;
        remove(host.c_str());
        if (!good || rename(part.c_str(), host.c_str()) != 0)
        {
            remove(part.c_str());
            pf::logError("install: %s could not be written; is the memory card full?", host.c_str());
            return false;
        }
        ++written;
        bytes += data.size();
    }
    show(count);
    pf::logInfo("install: %u files written (%u MB), %u were there already, %u ms", unsigned(written), unsigned(bytes >> 20),
                unsigned(kept), unsigned((sceKernelGetProcessTimeLow() - start) / 1000));
    return true;
}

}
