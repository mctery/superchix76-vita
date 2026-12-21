// file_check=1 in sc76.cfg: before the game starts, every file of the data folder up to 4 MB is read through the runtime's file
// class in pieces of random size from random places and compared with the file itself, and what the kept directory listings say
// about it is compared with the system's answer.
#include <lib/file.h>
#include <lib/winapp.h>
#include <platform/log.h>
#include <sys/stat.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace win32
{

static unsigned s_files = 0, s_folders = 0, s_reads = 0, s_errors = 0;

static void checkFile(const std::string& path, const WIN32_FIND_DATAA& data)
{
    const std::string host = File::readHost(File::hostPath(path.c_str()));       // or the installer's
    struct stat status;
    memset(&status, 0, sizeof(status));
    if (stat(host.c_str(), &status) != 0 || x86::reg32(status.st_size) != data.nFileSizeLow)
    {
        ++s_errors;
        pf::logError("file check: %s is %ld bytes long, the listing says %u", path.c_str(), long(status.st_size), unsigned(data.nFileSizeLow));
    }
    if (status.st_size > 4 * 1024 * 1024)
        return;
    std::vector<x86::reg8> whole(size_t(status.st_size) + 1), piece(70000);
    FILE* f = fopen(host.c_str(), "rb");
    const size_t size = f ? fread(whole.data(), 1, whole.size(), f) : 0;
    if (f)
        fclose(f);
    File file(path.c_str(), GENERIC_READ, 0, OPEN_EXISTING);
    bool good = size == size_t(status.st_size) && file.seek(2, 0) == size && file.seek(0, 0) == 0;
    size_t position = 0;
    for (int i = 0; i < 40 && good; ++i)
    {
        const unsigned kind = unsigned(rand()) % 4;
        if (kind == 0 && size)
            position = file.seek(0, x86::sreg32(size_t(rand()) % size));
        else if (kind == 1 && position >= 5)
            position = file.seek(1, -5);
        const x86::reg32 wanted = rand() % 5 ? x86::reg32(rand()) % 200 : x86::reg32(rand()) % 70000;
        x86::reg32 read = 0;
        const size_t expected = std::min(size_t(wanted), size - std::min(size, position));
        if (!file.readBuffered(piece.data(), wanted, &read))
            file.read(piece.data(), wanted, &read);
        good = read == expected && memcmp(piece.data(), whole.data() + position, read) == 0;
        position += read;
        good = good && file.seek(1, 0) == position;
        ++s_reads;
    }
    ++s_files;
    if (!good)
    {
        ++s_errors;
        pf::logError("file check: %s read wrongly near %u", path.c_str(), unsigned(position));
    }
}

static void checkFolder(const std::string& folder)
{
    ++s_folders;
    FileEnumerator search((folder + "*.*").c_str());
    WIN32_FIND_DATAA data;
    std::vector<WIN32_FIND_DATAA> found;
    while (search.findNext(&data))
        found.push_back(data);
    for (const WIN32_FIND_DATAA& d : found)
        if (d.dwFileAttributes & 16)
            checkFolder(folder + d.cFileName + "\\");
        else
            checkFile(folder + d.cFileName, d);
}

void checkFiles()
{
    const uint32_t start = unsigned(clock());
    checkFolder("C:\\");
    pf::logInfo("file check: %u files in %u folders, %u reads, %u errors, %u ms", s_files, s_folders, s_reads, s_errors,
                unsigned((unsigned(clock()) - start) / (CLOCKS_PER_SEC / 1000)));
}

}
