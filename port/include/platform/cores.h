#ifndef PLATFORM_CORES_H_
#define PLATFORM_CORES_H_

namespace pf { namespace cores
{

enum Role
{
    Game,
    Render,
    Main,
    Audio,
    Helper,
    Io,
    RoleCount
};

void init();

bool hasCore3();
bool core3Waited();
int core(Role role);
int mask(Role role);
const char* name(Role role);

inline int renderCore() { return core(Render); }
inline int renderMask() { return mask(Render); }

}}

#endif
