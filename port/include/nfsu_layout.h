// The runtime taken from UG1VITA reads the guest layout through this name. SuperChix '76: the executable, then the three
// helper DLLs at the bases generate_sc76.py gives them; the guest heap starts above them.
#ifndef NFSU_LAYOUT_H_
#define NFSU_LAYOUT_H_
#include <x86.h>
namespace nfsu { namespace layout {
constexpr x86::reg32 imageBase = 0x400000;
constexpr x86::reg32 imageEnd = 0x5e0000;
}}
#endif
