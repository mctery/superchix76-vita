#ifndef LIB_TEB_H_
#define LIB_TEB_H_

#include <x86.h>

namespace win32 { namespace teb
{

static const x86::reg32 Size            = 0x1000;
static const x86::reg32 ExceptionList   = 0x000;
static const x86::reg32 StackBase       = 0x004;
static const x86::reg32 StackLimit      = 0x008;
static const x86::reg32 Self            = 0x018;
static const x86::reg32 ProcessId       = 0x020;
static const x86::reg32 ThreadId        = 0x024;
static const x86::reg32 LastError       = 0x034;
static const x86::reg32 TlsSlots        = 0xe10;
static const x86::reg32 TlsSlotCount    = 64;
static const x86::reg32 HostLock        = 0xff0;
static const x86::reg32 HostControl     = 0xff8;

static const x86::reg32 GuestProcessId  = 1;

}}

#endif
