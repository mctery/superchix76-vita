#include <lib/file.h>
#include <winapi/extra.h>
#include <port/preload.h>
#include <platform/filesystem.h>
#include <platform/log.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <dirent.h>
#include <fcntl.h>
#include <unistd.h>
#include <cctype>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <psp2/io/stat.h>
#include <platform/sync.h>
#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace win32
{

static std::string s_currentDirectory = "C:\\";
static std::string s_dataDirectory = "ux0:data/SuperChix76/";
static std::string s_cdDirectory = "ux0:data/SuperChix76/";
static std::string s_baseDirectory;

static std::string inBase(const std::string& host)
{
    const size_t n = s_dataDirectory.size() - 1;
    if (s_baseDirectory.empty() || host.compare(0, n, s_dataDirectory, 0, n) || (host.size() > n && host[n] != '/'))
        return std::string();
    return s_baseDirectory.substr(0, s_baseDirectory.size() - 1) + host.substr(n);
}

static bool isSeparator(char c)
{
    return c == '\\' || c == '/';
}

static std::string resolveDots(const std::string& path)
{
    std::string result = path.substr(0, 2);
    result[0] = char(toupper(result[0]));
    std::vector<std::string> parts;
    std::string::size_type start = 2;
    while (start <= path.size())
    {
        std::string::size_type end = start;
        while (end < path.size() && !isSeparator(path[end]))
            end++;
        std::string part = path.substr(start, end - start);
        if (part == "..")
        {
            if (!parts.empty())
                parts.pop_back();
        }
        else if (!part.empty() && part != ".")
        {
            parts.push_back(part);
        }
        start = end + 1;
    }
    for (std::vector<std::string>::const_iterator it = parts.begin(); it != parts.end(); ++it)
        result += "\\" + *it;
    if (parts.empty() || (!path.empty() && isSeparator(path.back())))
        result += "\\";
    return result;
}

static std::string normalizeGuestDirectory(const std::string& path)
{
    std::string result = resolveDots(path);
    if (!isSeparator(result.back()))
        result += "\\";
    return result;
}

static std::string absoluteGuestPath(const std::string& path)
{
    if (path.size() >= 2 && path[1] == ':')
        return path;
    if (!path.empty() && isSeparator(path[0]))
        return s_currentDirectory.substr(0, 2) + path;
    return s_currentDirectory + path;
}

static std::string normalizePath(const std::string& input);

static std::string moveToRoot(const std::string& path)
{
    std::string device = path;
    for (size_t i = 0; i < device.size(); ++i)
        device[i] = char(tolower(device[i]));
    if (device == "nul" || device == "conin$")
        return s_dataDirectory + "nul.tmp";
    if (device == "conout$")
        return "tty0:";
    std::string full = resolveDots(absoluteGuestPath(path));
    std::string rest = full.substr(2);
    while (!rest.empty() && isSeparator(rest[0]))
        rest.erase(0, 1);
    if (toupper(full[0]) == 'D')
    {
        const std::string host = disc::hostFile(rest);
        return host.empty() ? s_dataDirectory + "disc/missing" : host;
    }
    const std::string& root = s_dataDirectory;
    return root + pf::resolveCase(root, normalizePath(rest));
}

static std::string normalizePath(const std::string& input)
{
    std::string path;
    path.reserve(input.size());
    for (std::string::const_iterator it = input.begin(); it != input.end(); ++it)
    {
        char c = char(tolower(*it));
        if (c == '\\')
            c = '/';
        if (c == '/' && !path.empty() && path.back() == '/')
            continue;
        path += c;
    }
    return path;
}

static bool wildcardMatch(const char* pattern, const char* name)
{
    const char* star = nullptr;
    const char* starName = nullptr;
    while (*name)
    {
        if (*pattern == '*')
        {
            star = pattern++;
            starName = name;
        }
        else if (*pattern == '?' || tolower(*pattern) == tolower(*name))
        {
            pattern++;
            name++;
        }
        else if (star)
        {
            pattern = star + 1;
            name = ++starName;
        }
        else
        {
            return false;
        }
    }
    while (*pattern == '*')
        pattern++;
    return *pattern == 0;
}

struct Listing
{
    std::vector<WIN32_FIND_DATAA>           entries;
    std::unordered_map<std::string, size_t> byName;
    std::unordered_set<std::string>         fromBase;
};
static std::unordered_map<std::string, Listing> s_listings;
static std::unordered_map<std::string, const Listing*> s_folders;
static pf::LwMutex s_listingsLock("listings");

static std::string lower(std::string s)
{
    for (char& c : s)
        c = char(tolower(c));
    return s;
}

static void readEntries(const std::string& path, Listing& listing, bool base)
{
    DIR* d = opendir(path.c_str());
    if (!d)
        return;
    while (const struct dirent* entry = readdir(d))
    {
        const std::string name = lower(entry->d_name);
        if (base && listing.byName.count(name))
            continue;
        WIN32_FIND_DATAA data;
        memset(&data, 0, sizeof(data));
        data.dwFileAttributes = SCE_S_ISDIR(entry->d_stat.st_mode) ? 16 : 0;
        data.nFileSizeLow = x86::reg32(entry->d_stat.st_size);
        strncpy(data.cFileName, entry->d_name, sizeof(data.cFileName) - 1);
        listing.byName[name] = listing.entries.size();
        listing.entries.push_back(data);
        if (base)
            listing.fromBase.insert(name);
    }
    closedir(d);
}

static void readDirectory(const std::string& path, Listing& listing)
{
    readEntries(path, listing, false);
    const std::string base = inBase(path);
    if (!base.empty())
        readEntries(base, listing, true);
}

static const Listing& listingOf(const std::string& path)
{
    const auto known = s_listings.find(path);
    if (known != s_listings.end())
        return known->second;
    Listing& listing = s_listings[path];
    readDirectory(path, listing);
    return listing;
}

static std::string forReading(const std::string& host)
{
    if (inBase(host).empty() || host.size() < s_dataDirectory.size())
        return host;
    const size_t slash = host.rfind('/');
    pf::LwLockGuard guard(s_listingsLock);
    return listingOf(host.substr(0, slash)).fromBase.count(lower(host.substr(slash + 1))) ? inBase(host) : host;
}

static void prepareWrite(const std::string& host, bool keep)
{
    if (inBase(host).empty())
        return;
    for (size_t slash = host.find('/', s_dataDirectory.size()); slash != std::string::npos; slash = host.find('/', slash + 1))
    {
        const std::string folder = host.substr(0, slash);
        if (mkdir(folder.c_str(), 0777) == 0)
            File::changed(folder);
    }
    const std::string from = forReading(host);
    if (!keep || from == host)
        return;
    FILE* in = fopen(from.c_str(), "rb");
    FILE* out = in ? fopen(host.c_str(), "wb") : nullptr;
    std::vector<char> buffer(16384);
    size_t n;
    while (out && (n = fread(buffer.data(), 1, buffer.size(), in)) > 0)
        fwrite(buffer.data(), 1, n, out);
    if (out)
        fclose(out);
    if (in)
        fclose(in);
    File::changed(host);
}

void File::changed(const std::string& path)
{
    const size_t slash = path.rfind('/');
    pf::LwLockGuard guard(s_listingsLock);
    if (slash == std::string::npos)
    {
        s_listings.clear();
        s_folders.clear();
        return;
    }
    const auto known = s_listings.find(path.substr(0, slash));
    if (known == s_listings.end())
        return;
    for (auto it = s_folders.begin(); it != s_folders.end(); )
        it = it->second == &known->second ? s_folders.erase(it) : std::next(it);
    s_listings.erase(known);
}

std::vector<WIN32_FIND_DATAA> File::list(const std::string& folder)
{
    pf::LwLockGuard guard(s_listingsLock);
    return listingOf(folder).entries;
}

static bool findIn(const Listing& listing, const std::string& name, WIN32_FIND_DATAA* data)
{
    const auto entry = listing.byName.find(lower(name));
    if (entry == listing.byName.end())
        return false;
    *data = listing.entries[entry->second];
    return true;
}

bool File::find(const char* path, WIN32_FIND_DATAA* data)
{
    const char* name = strrchr(path, '\\');
    if (name && toupper(path[0]) == 'C' && path[1] == ':' && name[1] && name[1] != '.' && !strchr(name, '/'))
    {
        const std::string folder(path, size_t(name + 1 - path));
        {
            pf::LwLockGuard guard(s_listingsLock);
            const auto known = s_folders.find(folder);
            if (known != s_folders.end())
                return findIn(*known->second, name + 1, data);
        }
        const std::string host = hostPath(folder.c_str());
        pf::LwLockGuard guard(s_listingsLock);
        return findIn(*(s_folders[folder] = &listingOf(host)), name + 1, data);
    }
    const std::string host = hostPath(path);
    const size_t slash = host.rfind('/');
    if (slash == std::string::npos || host.size() <= s_dataDirectory.size() || host.compare(0, s_dataDirectory.size(), s_dataDirectory)
        || toupper(absoluteGuestPath(path)[0]) == 'D')
    {
        struct stat buffer;
        memset(&buffer, 0, sizeof(buffer));
        if (stat(host.c_str(), &buffer) != 0)
            return false;
        memset(data, 0, sizeof(*data));
        data->dwFileAttributes = S_ISDIR(buffer.st_mode) ? 16 : 0;
        data->nFileSizeLow = x86::reg32(buffer.st_size);
        strncpy(data->cFileName, host.c_str() + (slash == std::string::npos ? 0 : slash + 1), sizeof(data->cFileName) - 1);
        return true;
    }
    pf::LwLockGuard guard(s_listingsLock);
    return findIn(listingOf(host.substr(0, slash)), host.substr(slash + 1), data);
}

FileEnumerator::FileEnumerator(const char* filename)
    :   m_index(-1)
{
    if (!strpbrk(filename, "*?"))
    {
        WIN32_FIND_DATAA data;
        if (File::find(filename, &data))
            m_files.push_back(data);
        return;
    }
    m_pattern = moveToRoot(filename);
    pf::logDebug("Enumerate %s", m_pattern.c_str());
    size_t pos = m_pattern.find("*.*");
    if (pos != std::string::npos)
        m_pattern.replace(pos, 3, "*");
    const size_t lastSlash = m_pattern.rfind('/');
    const std::string filePattern = lastSlash == std::string::npos ? m_pattern : m_pattern.substr(lastSlash + 1);
    const std::string directory = lastSlash == std::string::npos ? s_dataDirectory.substr(0, s_dataDirectory.size() - 1) : m_pattern.substr(0, lastSlash);
    pf::LwLockGuard guard(s_listingsLock);
    for (const WIN32_FIND_DATAA& data : listingOf(directory).entries)
        if (wildcardMatch(filePattern.c_str(), data.cFileName))
            m_files.push_back(data);
}

FileEnumerator::~FileEnumerator()
{
}

bool FileEnumerator::findNext(WIN32_FIND_DATAA *data)
{
    m_index++;
    if (size_t(m_index) >= m_files.size())
    {
        return false;
    }
    else
    {
        memcpy(data, &m_files[m_index], sizeof(*data));
        return true;
    }
}

struct ReadFilterEntry
{
    std::string             suffix;
    File::ReadFilter        filter;
};

static std::vector<ReadFilterEntry> s_readFilters;

void File::setReadFilter(const char* pathSuffix, ReadFilter filter)
{
    s_readFilters.push_back(ReadFilterEntry{ pathSuffix, filter });
}

void File::initReadFilter()
{
    m_readFilter = nullptr;
    for (const ReadFilterEntry& entry : s_readFilters)
    {
        if (m_filename.size() >= entry.suffix.size()
            && m_filename.compare(m_filename.size() - entry.suffix.size(), entry.suffix.size(), entry.suffix) == 0)
            m_readFilter = entry.filter;
    }
}

File::File(int file, const char* name)
    :   m_file(dup(file))
    ,   m_filename(name)
{
    initReadFilter();
}

File::File(const File& other)
    :   m_file(other.m_memory ? -1 : open(other.m_filename.c_str(), O_RDONLY, 0664))
    ,   m_filename(other.m_filename)
    ,   m_readFilter(other.m_readFilter)
    ,   m_readOnly(true)
    ,   m_memory(other.m_memory)
    ,   m_memorySize(other.m_memorySize)
{
    pf::logDebug("opening file %s for Map", m_filename.c_str());
}

File::File(const char* path, x86::reg32 mode, x86::reg32 flags, x86::reg32 creationFlags)
    :   m_file(-1)
    ,   m_filename(moveToRoot(path))
{
    RC_USE(flags);
    initReadFilter();
    const bool reads = (mode & (GENERIC_READ | GENERIC_ALL | FILE_READ_DATA)) != 0;
    const bool writes = (mode & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA)) != 0;
    if ((writes || creationFlags != OPEN_EXISTING) && toupper(absoluteGuestPath(path)[0]) == 'D')
    {
        errno = EROFS;
        return;
    }
    int openFlags = writes ? (reads ? O_RDWR : O_WRONLY) : O_RDONLY;
    switch(creationFlags)
    {
    case CREATE_NEW:
        openFlags |= O_CREAT | O_EXCL;
        break;
    case CREATE_ALWAYS:
        openFlags |= O_CREAT | O_TRUNC;
        break;
    case OPEN_ALWAYS:
        openFlags |= O_CREAT;
        break;
    case OPEN_EXISTING:
        break;
    case TRUNCATE_EXISTING:
        openFlags |= O_TRUNC;
        break;
    default:
        pf::logError("CreateFile %s: unknown creation disposition %u", m_filename.c_str(), unsigned(creationFlags));
        return;
    }
    if (m_filename == s_dataDirectory + "nul.tmp")
        openFlags |= O_CREAT;

    m_readOnly = !writes;
    const bool changes = writes || creationFlags != OPEN_EXISTING;
    if (changes)
    {
        port::preload::drop(m_filename);
        prepareWrite(m_filename, creationFlags == OPEN_EXISTING || creationFlags == OPEN_ALWAYS);
    }
    else if (!m_readFilter && port::preload::find(m_filename, &m_memory, &m_memorySize))
        return;
    else
        m_filename = forReading(m_filename);
    m_file = open(m_filename.c_str(), openFlags, 0664);
    if (changes)
        changed(m_filename);
    if (m_file == -1)
    {
        const size_t length = m_filename.size();
        bool known = false;
        for (const char* end : { ".bif", "/a-rus.ob", "/proba.ob", "/yellow.wlb", "/dlls.ini" })
            known |= length > strlen(end) && !strcasecmp(m_filename.c_str() + length - strlen(end), end);
        if (!known || errno != ENOENT)
            pf::logInfo("file %s not opened (errno %d)", m_filename.c_str(), errno);
    }
    else
    {
        pf::logDebug("opening file %s", m_filename.c_str());
    }
}

File::~File()
{
    if (m_file != -1)
    {
        close(m_file);
        if (!m_readOnly)
            changed(m_filename);
        pf::logDebug("closing file %s", m_filename.c_str());
    }
}

x86::reg32 File::seek(x86::reg32 mode, x86::sreg32 offset)
{
    if (m_file < 0 && !m_memory)
        return x86::reg32(-1);
    int seekMode = 0;
    switch(mode)
    {
    case 0:
        seekMode = SEEK_SET;
        break;
    case 1:
        seekMode = SEEK_CUR;
        break;
    case 2:
        seekMode = SEEK_END;
        break;
    default:
        RC_ASSERT(false);
        break;
    }
    if (m_readOnly)
    {
        const off_t position = offset + (seekMode == SEEK_SET ? 0 : seekMode == SEEK_CUR ? m_position : off_t(size()));
        if (position < 0)
            return x86::reg32(-1);
        m_position = position;
        return x86::reg32(position);
    }
    return x86::reg32(lseek(m_file, offset, seekMode));
}

int File::readAt(off_t position, void* buffer, x86::reg32 max)
{
    int result = -1;
    if (m_systemPosition == position || lseek(m_file, position, SEEK_SET) == position)
        result = int(::read(m_file, buffer, max));
    if (result < 0)
    {
        const int error = errno;
        const bool reopened = reopenAt(position);
        pf::logError("file %s: read of %u bytes at %ld failed (errno %d)%s", m_filename.c_str(), unsigned(max), long(position), error,
                     reopened ? ", opened again" : ", not opened again");
        if (reopened)
            result = int(::read(m_file, buffer, max));
    }
    m_systemPosition = result < 0 ? off_t(-1) : position + result;
    return result;
}

bool File::readBuffered(void* buffer, x86::reg32 max, x86::reg32* totalRead)
{
    if (m_memory)
    {
        if (m_position > off_t(m_memorySize) || max > m_memorySize - x86::reg32(m_position))
            return false;
        memcpy(buffer, m_memory + m_position, max);
        m_position += max;
        *totalRead = max;
        return true;
    }
    if (!m_readOnly || m_position < m_bufferStart || m_position + off_t(max) > m_bufferStart + off_t(m_bufferUsed))
        return false;
    memcpy(buffer, &m_buffer[size_t(m_position - m_bufferStart)], max);
    m_position += max;
    *totalRead = max;
    return true;
}

x86::reg32 File::read(void* buffer, x86::reg32 max, x86::reg32* totalRead)
{
    if (m_memory)
    {
        const x86::reg32 left = m_position < off_t(m_memorySize) ? m_memorySize - x86::reg32(m_position) : 0, n = std::min(left, max);
        memcpy(buffer, m_memory + m_position, n);
        m_position += n;
        *totalRead = n;
        return 1;
    }
    if (m_file < 0)
    {
        *totalRead = 0;
        return 0;
    }
    if (!m_readOnly)
    {
        const off_t offset = m_readFilter ? lseek(m_file, 0, SEEK_CUR) : 0;
        *totalRead = x86::reg32(::read(m_file, buffer, max));
        if (m_readFilter && offset >= 0 && *totalRead != x86::reg32(-1))
            m_readFilter(x86::reg32(offset), static_cast<x86::reg8*>(buffer), *totalRead);
        return *totalRead != x86::reg32(-1);
    }
    static const size_t BufferSize = 32 * 1024;
    x86::reg8* out = static_cast<x86::reg8*>(buffer);
    x86::reg32 done = 0;
    while (done < max)
    {
        if (m_position >= m_bufferStart && m_position < m_bufferStart + off_t(m_bufferUsed))
        {
            const size_t at = size_t(m_position - m_bufferStart), n = std::min(m_bufferUsed - at, size_t(max - done));
            memcpy(out + done, &m_buffer[at], n);
            m_position += off_t(n);
            done += x86::reg32(n);
            continue;
        }
        const bool direct = m_readFilter || max - done >= BufferSize / 2;
        if (!direct && m_buffer.empty())
            m_buffer.resize(BufferSize);
        const int n = readAt(m_position, direct ? out + done : m_buffer.data(), direct ? max - done : x86::reg32(BufferSize));
        if (n < 0 && !done)
        {
            *totalRead = x86::reg32(-1);
            return 0;
        }
        if (n <= 0)
            break;
        if (direct)
        {
            if (m_readFilter)
                m_readFilter(x86::reg32(m_position), out + done, x86::reg32(n));
            m_position += n;
            done += x86::reg32(n);
        }
        else
        {
            m_bufferStart = m_position;
            m_bufferUsed = size_t(n);
        }
    }
    *totalRead = done;
    return 1;
}

bool File::reopenAt(off_t position)
{
    const int file = open(m_filename.c_str(), O_RDONLY, 0664);
    if (file < 0)
        return false;
    if (lseek(file, position, SEEK_SET) != position)
    {
        close(file);
        return false;
    }
    if (m_file >= 0)
        close(m_file);
    m_file = file;
    m_systemPosition = position;
    return true;
}

x86::reg32 File::write(const void* buffer, x86::reg32 max, x86::reg32* totalWritten)
{
    *totalWritten = x86::reg32(::write(m_file, buffer, max));
    return *totalWritten == max;
}

x86::reg32 File::truncate()
{
    pf::logDebug("Truncating file %s", m_filename.c_str());
    if (m_file < 0)
        return 0;
    return ftruncate(m_file, lseek(m_file, 0, SEEK_CUR)) == 0;
}

x86::reg32 File::size() const
{
    if (m_memory)
        return m_memorySize;
    struct stat buffer;
    memset(&buffer, 0, sizeof(buffer));
    fstat(m_file, &buffer);
    return x86::reg32(buffer.st_size);
}

std::string File::getCurrentDirectory()
{
    std::string result = s_currentDirectory;
    if (result.size() > 3)
        result.pop_back();
    return result;
}

bool File::setCurrentDirectory(const char* path)
{
    std::string directory = normalizeGuestDirectory(absoluteGuestPath(path));
    std::string host = moveToRoot(directory);
    struct stat buffer;
    memset(&buffer, 0, sizeof(buffer));
    const auto folder = [&](const std::string& p) { return !p.empty() && stat(p.c_str(), &buffer) == 0 && S_ISDIR(buffer.st_mode); };
    if (!folder(host) && !folder(inBase(host)))
    {
        pf::logError("SetCurrentDirectory %s: not found (%s)", path, host.c_str());
        return false;
    }
    s_currentDirectory = directory;
    pf::logDebug("current directory %s", s_currentDirectory.c_str());
    return true;
}

void File::setDataDirectory(const char* path)
{
    s_dataDirectory = path;
    if (s_dataDirectory.empty() || s_dataDirectory.back() != '/')
        s_dataDirectory.append("/");
}

void File::setBaseDirectory(const char* path)
{
    s_baseDirectory = path;
    if (!s_baseDirectory.empty() && s_baseDirectory.back() != '/')
        s_baseDirectory.append("/");
    changed();
}

std::string File::readHost(const std::string& host)
{
    return forReading(host);
}

void File::setCdDirectory(const char* path)
{
    s_cdDirectory = path;
    if (s_cdDirectory.empty() || s_cdDirectory.back() != '/')
        s_cdDirectory.append("/");
}

bool File::diskSpace(x86::reg64* total, x86::reg64* free)
{
    return pf::diskSpace(s_dataDirectory, total, free);
}

std::string File::hostPath(const char* path)
{
    std::string host = moveToRoot(path);
    while (host.size() > 1 && host.back() == '/')
        host.pop_back();
    return host;
}

x86::reg32 File::remove(const char *filename)
{
    std::string f = moveToRoot(filename);
    port::preload::drop(f);
    if (unlink(f.c_str()) != 0)
    {
        pf::logError("unable to delete file %s", filename);
        return 0;
    }
    else
    {
        pf::logDebug("Deleting file %s", filename);
        changed(f);
        return 1;
    }
}

}
