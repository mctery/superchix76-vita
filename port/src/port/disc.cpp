// Drive D: the user's CD image, as .cue and .bin (with the music tracks) or as a data track alone (disc.iso). Files are
// copied out of the ISO 9660 data track when the game first opens them.
#include <winapi/extra.h>
#include <platform/log.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <dirent.h>
#include <sys/stat.h>

namespace win32 { namespace disc
{

static const uint32_t Sector = 2048;
static FILE* s_image = nullptr;
static std::string s_cache, s_label, s_path;
static uint32_t s_sectorSize = Sector, s_sectorData = 0;    // bytes per sector of the image, user data within one
static std::vector<Track> s_tracks;
static x86::reg32 s_serial = 0;
static uint32_t s_rootSector = 0, s_rootSize = 0, s_volumeSectors = 0;

static uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

static bool readAt(uint32_t sector, void* data, uint32_t size)
{
    uint8_t* to = static_cast<uint8_t*>(data);
    if (s_sectorSize == Sector)
        return fseek(s_image, long(sector) * Sector, SEEK_SET) == 0 && fread(to, 1, size, s_image) == size;
    std::vector<uint8_t> raw(32 * s_sectorSize);
    while (size)
    {
        const uint32_t count = std::min<uint32_t>(32, (size + Sector - 1) / Sector);
        if (fseek(s_image, long(sector) * s_sectorSize, SEEK_SET) != 0
            || fread(raw.data(), s_sectorSize, count, s_image) != count)
            return false;
        for (uint32_t i = 0; i < count; ++i, ++sector)
        {
            const uint32_t n = std::min(size, Sector);
            memcpy(to, &raw[i * s_sectorSize + s_sectorData], n);
            to += n;
            size -= n;
        }
    }
    return true;
}

// The first .cue of the folder: one .bin with every track. Sectors count from the start of the .bin.
static bool openCue(const std::string& folder)
{
    std::string name;
    if (DIR* directory = opendir(folder.c_str()))
    {
        while (const dirent* entry = readdir(directory))
        {
            const size_t length = strlen(entry->d_name);
            if (length > 4 && strcasecmp(entry->d_name + length - 4, ".cue") == 0 && (name.empty() || entry->d_name < name))
                name = entry->d_name;
        }
        closedir(directory);
    }
    FILE* cue = name.empty() ? nullptr : fopen((folder + "/" + name).c_str(), "rb");
    if (!cue)
        return false;
    char line[512], text[256];
    unsigned number, minute, second, frame;
    while (fgets(line, sizeof(line), cue))
    {
        const char* at = line + strspn(line, " \t");
        if (sscanf(at, "FILE \"%255[^\"]\"", text) == 1 && s_path.empty())
            s_path = folder + "/" + text;
        else if (sscanf(at, "TRACK %u %255s", &number, text) == 2)
        {
            s_tracks.push_back(Track{ strncmp(text, "AUDIO", 5) == 0, 0, 0 });
            if (s_tracks.size() == 1)
            {
                s_sectorSize = strstr(text, "2048") ? 2048 : 2352;
                s_sectorData = s_sectorSize == 2048 ? 0 : strncmp(text, "MODE2", 5) == 0 ? 24 : 16;
            }
        }
        else if (sscanf(at, "INDEX 01 %u:%u:%u", &minute, &second, &frame) == 3 && !s_tracks.empty())
            s_tracks.back().start = (minute * 60 + second) * 75 + frame;
    }
    fclose(cue);
    s_image = fopen(s_path.c_str(), "rb");
    if (s_image && s_tracks.size() > 1 && s_sectorSize != 2352)
        s_tracks.resize(1);     // the sound of a .bin with mixed sector sizes cannot be addressed
    if (!s_image || s_tracks.empty() || s_tracks[0].audio)
    {
        pf::logError("disc: %s: %s cannot be used", name.c_str(), s_path.c_str());
        if (s_image)
            fclose(s_image);
        s_image = nullptr;
        s_tracks.clear();
        s_sectorSize = Sector;
        s_sectorData = 0;
        return false;
    }
    return true;
}

bool insert(const char* folder, const char* cacheDirectory)
{
    s_cache = cacheDirectory;
    if (!openCue(folder))
    {
        s_path = std::string(folder) + "/disc.iso";
        s_image = fopen(s_path.c_str(), "rb");
        if (!s_image)
        {
            pf::logInfo("disc: no .cue and no disc.iso in %s, drive D: is empty", folder);
            return false;
        }
        s_tracks.push_back(Track{ false, 0, 0 });
    }
    fseek(s_image, 0, SEEK_END);
    uint32_t end = uint32_t(ftell(s_image)) / s_sectorSize;
    for (size_t i = s_tracks.size(); i--; end = s_tracks[i].start)
        s_tracks[i].length = end > s_tracks[i].start ? end - s_tracks[i].start : 0;
    const char* isoPath = s_path.c_str();
    uint8_t volume[Sector], joliet[Sector];
    if (!readAt(16, volume, Sector) || volume[0] != 1 || memcmp(volume + 1, "CD001", 5) != 0)
    {
        pf::logError("disc: %s is not a CD data track", isoPath);
        fclose(s_image);
        s_image = nullptr;
        return false;
    }
    s_rootSector = le32(volume + 156 + 2);
    s_rootSize = le32(volume + 156 + 10);
    s_volumeSectors = le32(volume + 80);
    // Windows takes the name and serial number from the Joliet descriptor when the disc has one.
    const bool wide = readAt(17, joliet, Sector) && joliet[0] == 2 && memcmp(joliet + 1, "CD001", 5) == 0;
    const uint8_t* source = wide ? joliet : volume;
    for (int i = 0; i < 32; i += wide ? 2 : 1)
        s_label += char(source[40 + i + (wide ? 1 : 0)]);
    while (!s_label.empty() && (s_label.back() == ' ' || s_label.back() == 0))
        s_label.pop_back();
    uint8_t sum[4] = { 0, 0, 0, 0 };
    for (uint32_t i = 0; i < Sector; ++i)
        sum[i & 3] = uint8_t(sum[i & 3] + source[i]);
    s_serial = x86::reg32(sum[0]) << 24 | sum[1] << 16 | sum[2] << 8 | sum[3];
    pf::logInfo("disc: D: is \"%s\", serial %04x-%04x, %u music tracks", s_label.c_str(), unsigned(s_serial >> 16),
                unsigned(s_serial & 0xffff), unsigned(s_tracks.size() - 1));
    return true;
}

const std::vector<Track>& tracks() { return s_tracks; }
const std::string& imagePath() { return s_path; }
bool present() { return s_image != nullptr; }
const char* label() { return s_label.c_str(); }
x86::reg32 serial() { return s_serial; }
x86::reg32 sectors() { return s_volumeSectors; }

static bool findEntry(uint32_t sector, uint32_t size, const std::string& name, uint32_t* outSector, uint32_t* outSize)
{
    std::vector<uint8_t> data((size + Sector - 1) & ~(Sector - 1));
    if (!readAt(sector, data.data(), data.size()))
        return false;
    for (uint32_t at = 0; at < data.size();)
    {
        const uint8_t* e = &data[at];
        if (!e[0])
        {
            at = (at / Sector + 1) * Sector;
            continue;
        }
        std::string entry(reinterpret_cast<const char*>(e + 33), e[32]);
        entry = entry.substr(0, entry.find(';'));
        if (!entry.empty() && entry.back() == '.')
            entry.pop_back();
        if (strcasecmp(entry.c_str(), name.c_str()) == 0)
        {
            *outSector = le32(e + 2);
            *outSize = le32(e + 10);
            return true;
        }
        at += e[0];
    }
    return false;
}

// Where a path on the disc lies; flat: the name of its copy in the cache.
static bool locate(const std::string& path, uint32_t* outSector, uint32_t* outSize, std::string* flat)
{
    if (!s_image)
        return false;
    uint32_t sector = s_rootSector, size = s_rootSize;
    std::string part;
    for (size_t i = 0; i <= path.size(); ++i)
    {
        const char c = i < path.size() ? path[i] : '/';
        if (c != '/' && c != '\\')
        {
            part += c;
            *flat += char(tolower(c));
            continue;
        }
        if (!part.empty() && !findEntry(sector, size, part, &sector, &size))
            return false;
        if (!part.empty())
            *flat += '_';
        part.clear();
    }
    *outSector = sector;
    *outSize = size;
    return true;
}

bool readFile(const std::string& path, std::vector<uint8_t>& data)
{
    uint32_t sector, size;
    std::string flat;
    if (!locate(path, &sector, &size, &flat))
        return false;
    data.resize(size);
    return readAt(sector, data.data(), size);
}

std::string hostFile(const std::string& path)
{
    uint32_t sector, size;
    std::string flat;
    if (!locate(path, &sector, &size, &flat))
        return std::string();
    const std::string host = s_cache + "/" + flat;
    struct stat status;
    if (stat(host.c_str(), &status) == 0 && uint32_t(status.st_size) == size)
        return host;
    mkdir(s_cache.c_str(), 0777);
    FILE* out = fopen(host.c_str(), "wb");
    if (!out)
        return std::string();
    std::vector<uint8_t> block(32 * Sector);
    for (uint32_t left = size; left; sector += 32)
    {
        const uint32_t n = left < block.size() ? left : uint32_t(block.size());
        if (!readAt(sector, block.data(), n))
            break;
        fwrite(block.data(), 1, n, out);
        left -= n;
    }
    fclose(out);
    pf::logInfo("disc: %s (%u bytes)", path.c_str(), unsigned(size));
    return host;
}

}}
