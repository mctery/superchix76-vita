#ifndef PLATFORM_PGO_H_
#define PLATFORM_PGO_H_

namespace pf { namespace pgo
{

#ifdef NFSU_PGO_GCOV
constexpr const char* FileName = "nfsu.gcov";
#else
constexpr const char* FileName = "nfsu.profraw";
#endif

void start(const char* path);
void stop();
void write();
void forget();

}}

#endif
