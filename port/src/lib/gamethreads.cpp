#include <lib/scheduler.h>

namespace win32 { namespace scheduler
{

void configureGameThreads()
{
    setStartThunk(0x006749CA, 0x4C, 0x50);
    setStartThunk(0x0063E4D0, 0x04, 0x08);
    setThreadRole(0x00654A90, pf::cores::Audio,  "audio mixer");
    setThreadRole(0x0063EA00, pf::cores::Helper, "EA timer");
    setThreadRole(0x006392F0, pf::cores::Io,     "EA file device");
    setThreadRole(0x00663330, pf::cores::Helper, "DNS lookup");
    setThreadRole(0x00668F00, pf::cores::Helper, "network pump");
    setThreadRole(0x00669E60, pf::cores::Helper, "TAPI");
    setThreadRole(0x0066FD80, pf::cores::Helper, "serial");
}

}}
