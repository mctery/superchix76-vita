#ifndef LIB_FPUCONTROL_H_
#define LIB_FPUCONTROL_H_

#include <cpu.h>

namespace win32 { namespace fpucontrol
{

void deviceCreated(x86::CPU& cpu, x86::reg32 behaviorFlags);

}}

#endif
