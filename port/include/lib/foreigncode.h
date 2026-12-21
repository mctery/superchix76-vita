#ifndef LIB_FOREIGNCODE_H_
#define LIB_FOREIGNCODE_H_

#include <lib/winapp.h>

namespace win32
{

typedef MethodPtr (*ForeignCodeResolver)(x86::reg32 address);

void setForeignCodeResolver(ForeignCodeResolver resolver);

}

#endif
