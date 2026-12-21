#ifndef LIB_IMPORTS_H_
#define LIB_IMPORTS_H_

#include <lib/winapp.h>

namespace win32
{

struct ImportEntry
{
    const char* dll;
    const char* name;
    MethodPtr   method;
};

const ImportEntry* importsBegin();
const ImportEntry* importsEnd();

}

#endif
