#ifndef NFSU_LAYOUT_H_
#define NFSU_LAYOUT_H_
#include <x86.h>
namespace nfsu { namespace layout {
constexpr x86::reg32 imageBase = 0x400000;
constexpr x86::reg32 imageEnd = 0x5e0000;
}}
#endif
