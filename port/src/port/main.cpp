// SuperChix '76 for the PS Vita: starts the translated HotChix2.exe with the user's own files.
// ux0:data/SuperChix76/ holds the user's CD image (.cue and .bin, or disc.iso without the music), the game installed from it at
// the first start (install.cpp) or copied there from a PC, sc76.cfg, registry.txt and sc76.log. An installer built with the owner's game files (build.py
// --game-files) has them in app0:SuperChix76/ instead: the data folder's own come first, and whatever is written goes there.
// Such an installer contains the game: only for the owner's own Vita.
#include "did3d.h"
#include "guest_module.h"
#include "install.h"
#include "preload.h"

#include <fpu.h>
#include <lib/file.h>
#include <lib/guest.h>
#include <lib/registry.h>
#include <mmx.h>
#include <platform/config.h>
#include <native.h>
#include <platform/cores.h>
#include <platform/gxm.h>
#include <platform/log.h>
#include <platform/perf.h>
#include <platform/pgo.h>
#include <platform/sync.h>
#include <sc76.h>
#include <winapi/extra.h>
#include <winapi/kernel32.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>
#include <dirent.h>
#include <sys/stat.h>
#include <cstdio>
#include <cstring>
#include <string>

extern "C" {
int          _newlib_heap_size_user      = 48 * 1024 * 1024;
unsigned int sceUserMainThreadStackSize  = 4 * 1024 * 1024;
}

namespace port { namespace watchdog { void start(int gameThread); } }   // watchdog.cpp
namespace d5use { void registerModule(win32::WinApplication& app); }
namespace d5usex { void registerModule(win32::WinApplication& app); }
namespace disw8r { void registerModule(win32::WinApplication& app); }

namespace pf { extern void (*g_showFatal)(const char* message); }     // log.cpp
namespace port { void notice(const std::string& title, const std::string& text); void showFatal(const char* message); }    // notice.cpp
namespace win32 { void traceCalls(WinApplication& app); void traceFunctions(WinApplication& app); void checkFiles(); }   // calltrace.cpp, functiontrace.cpp, filecheck.cpp

static const std::string s_data = "ux0:data/SuperChix76";
static const std::string s_base = "app0:SuperChix76";

static bool exists(const std::string& path)
{
    struct stat status;
    return stat(path.c_str(), &status) == 0;
}

// A file of the game: the one in the data folder, else the one in the installer.
static std::string gameFile(const std::string& name)
{
    const std::string data = s_data + "/" + name, base = s_base + "/" + name;
    return exists(data) || !exists(base) ? data : base;
}

// The folder with the CD image (a .cue, or disc.iso): the data folder, else the installer.
static std::string discFolder()
{
    for (const std::string& folder : { s_data, s_base })
        if (DIR* directory = opendir(folder.c_str()))
        {
            bool found = false;
            while (const dirent* entry = readdir(directory))
            {
                const size_t length = strlen(entry->d_name);
                found |= (length > 4 && strcasecmp(entry->d_name + length - 4, ".cue") == 0) || strcasecmp(entry->d_name, "disc.iso") == 0;
            }
            closedir(directory);
            if (found)
                return folder;
        }
    return s_data;
}

// The system folder the game checks its DirectX version in (winapi_extra.cpp has the versions).
static void makeSystemFolder()
{
    mkdir((s_data + "/windows").c_str(), 0777);
    mkdir((s_data + "/windows/system").c_str(), 0777);
    for (const char* name : { "ddraw.dll", "d3dim.dll", "dsound.dll", "dinput.dll" })
    {
        if (FILE* file = fopen((s_data + "/windows/system/" + name).c_str(), "ab"))
            fclose(file);
    }
}

// The settings of the game that are not left to the player: the joystick, so that the left stick steers by its position, the
// resolution of the Vita and all details. They are put into hcgs.ini before the game reads it. The player has the sounds.
static void fixSettings()
{
    const std::string path = s_data + "/hcgs.ini";
    std::string text;
    if (FILE* file = fopen(gameFile("hcgs.ini").c_str(), "rb"))
    {
        char buffer[512];
        for (size_t n; (n = fread(buffer, 1, sizeof(buffer), file)) > 0; )
            text.append(buffer, n);
        fclose(file);
    }
    const std::string before = text;
    if (text.empty())
        text = "[MainSection]\r\nMusicStatus=1\r\nCarEngineSound=1\r\nSFXSound=1\r\nVoices=1\r\n";
    for (const char* line : { "Controls=1", "GraphicDetails=2", "Driver=d3d", "Device=display", "Resolution=960x544x16" })
    {
        const size_t name = strchr(line, '=') - line + 1, at = text.find("\n" + std::string(line, name));
        if (at != std::string::npos)
            text.replace(at + 1, strcspn(text.c_str() + at + 1, "\r\n"), line);
        else
            text += (text.back() == '\n' ? "" : "\r\n") + std::string(line) + "\r\n";
    }
    if (text == before)
        return;
    if (FILE* file = fopen(path.c_str(), "wb"))
    {
        fwrite(text.data(), 1, text.size(), file);
        fclose(file);
    }
}

int main(int, char**)
{
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    mkdir("ux0:data", 0777);
    mkdir(s_data.c_str(), 0777);
    pf::logInit((s_data + "/sc76.log").c_str());
    pf::logInfo("SuperChix '76 port %s starting", NFSU_VERSION);
    x86::mmxSelfTest();
    x86::fpuSelfTest();
    pf::Config::load((s_data + "/sc76.cfg").c_str());
    rc::g_translated = pf::Config::getInt("translated", 0) != 0;        // tests: without the native functions
    pf::cores::init();
    pf::perf::init(pf::Config::getBool("timing_log", false), false);
#ifdef NFSU_PGO_GENERATE
    pf::pgo::start((s_data + "/sc76.gcov").c_str());                    // build.py --count
#endif
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    pf::g_showFatal = &port::showFatal;

    // The CD image, and from it the game when it is not there yet.
    const bool haveDisc = win32::disc::insert(discFolder().c_str(), (s_data + "/disc").c_str());
    bool installFailed = false;
    if (haveDisc && !exists(gameFile("HotChix2.exe")))
        installFailed = !port::installFromDisc(s_data);

    GuestModule exe, jpeg, audio, software;
    const bool installed = exists(s_base);
    pf::logInfo("game files: %s", installed ? "in the installer and the data folder" : "in the data folder");
    if (!exe.load(gameFile("HotChix2.exe"), "37ae3161d8b66542c0eb39e94269877f5f284660bcd0cbe52371891486175437", 0, nullptr)
        || !jpeg.load(gameFile("d5use.dll"), "735b07dd8e5c9eb2c6dabeb6edc7956946d9105cbfda4f03086fa0fd2cff9f0c", 0x500000, "d5use.dll")
        || !audio.load(gameFile("d5usex.dll"), "d06d14673b0c2ddb0d5f3bb97b91518158d55e87de75cfd0d798d5941ffc4c4c", 0x570000,
                       "d5usex.dll")
        || !software.load(gameFile("disw8R.dll"), "0c297072f80a3751929fd47da6f47f2362d225cc820a4a5e4727a19758c8a85a", 0x5c0000,
                          "disw8r.dll"))
    {
        port::notice("Game files needed", installFailed
                     ? "The game could not be installed from the CD image in ux0:data/SuperChix76/. Only the SuperChix '76 CD of 2000 fits, "
                       "and the image has to be complete. If the memory card is full, make room and start again. "
                       "ux0:data/SuperChix76/sc76.log names the file."
                     : "This port does not contain the game. Copy the image of your own SuperChix '76 CD (the .cue and the .bin file) "
                       "to\n\n    ux0:data/SuperChix76/\n\nand start again: the game is installed from it. Only the CD edition fits. If "
                       "HotChix2.exe is there already, it is another edition or damaged; ux0:data/SuperChix76/sc76.log names the file.");
        pf::g_showFatal = nullptr;
        pf::fatal("the game files are missing or not the CD edition");
    }
    std::vector<win32::Section> sections = exe.sections;
    sections.insert(sections.end(), jpeg.sections.begin(), jpeg.sections.end());
    sections.insert(sections.end(), audio.sections.begin(), audio.sections.end());
    sections.insert(sections.end(), software.sections.begin(), software.sections.end());

    if (!pf::gxm::Device::get().init())
        pf::fatal("graphics initialisation failed");
    win32::File::setDataDirectory((s_data + "/").c_str());
    if (installed)
        win32::File::setBaseDirectory((s_base + "/").c_str());
    port::preload::start(s_data + "/");
    makeSystemFolder();
    fixSettings();
    if (!haveDisc)
        port::notice("Game CD needed", "The game looks for its CD, and there is none. Copy the image of your own SuperChix '76 CD (the .cue "
                     "and the .bin file) to\n\n    ux0:data/SuperChix76/\n\nThe music is played from it as well.");
    win32::registry::load((s_data + "/registry.txt").c_str());
    win32::kernel32::setModulePath("C:\\HotChix2.exe");
    win32::kernel32::setResourceSection(0x400000, exe.resources);
    {
        sc76::Application app("\"C:\\HotChix2.exe\"", sections);
        d5use::registerModule(app);
        d5usex::registerModule(app);
        disw8r::registerModule(app);
        did3d::install(&app);
        // The game knows the resolutions of a table in its data: 640x480, 800x600, 1024x768, 1280x1024. The Vita's own takes the
        // place of the third. The game derives the height of its view from the mode, so nothing is stretched in it.
        const x86::reg32 screen[2] = { 960, 544 };
        memcpy(win32::g_guestBase + 0x4bc158, screen, sizeof(screen));
        win32::traceCalls(app);
        win32::traceFunctions(app);
        exe = jpeg = audio = software = GuestModule();
        if (!win32::File::setCurrentDirectory("C:\\"))
            pf::fatal("the game folder is missing");
        if (pf::Config::getBool("file_check", false))
            win32::checkFiles();
        pf::logInfo("entering the game");
        port::watchdog::start(pf::Thread::currentId());
        app.execute();
    }
    pf::logInfo("exiting");
    did3d::shutdown();
    pf::gxm::Device::get().shutdown();
    pf::logShutdown();
    sceKernelExitProcess(0);
    return 0;
}
