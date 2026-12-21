#include <psp2/kernel/clib.h>
#include <cstddef>

extern "C"
{

void __aeabi_memcpy(void* destination, const void* source, size_t count)
{
    sceClibMemcpy(destination, source, count);
}

void __aeabi_memcpy4(void* destination, const void* source, size_t count)
{
    sceClibMemcpy(destination, source, count);
}

void __aeabi_memcpy8(void* destination, const void* source, size_t count)
{
    sceClibMemcpy(destination, source, count);
}

void __aeabi_memmove(void* destination, const void* source, size_t count)
{
    sceClibMemmove(destination, source, count);
}

void __aeabi_memmove4(void* destination, const void* source, size_t count)
{
    sceClibMemmove(destination, source, count);
}

void __aeabi_memmove8(void* destination, const void* source, size_t count)
{
    sceClibMemmove(destination, source, count);
}

void __aeabi_memset(void* destination, size_t count, int value)
{
    sceClibMemset(destination, value, count);
}

void __aeabi_memset4(void* destination, size_t count, int value)
{
    sceClibMemset(destination, value, count);
}

void __aeabi_memset8(void* destination, size_t count, int value)
{
    sceClibMemset(destination, value, count);
}

void __aeabi_memclr(void* destination, size_t count)
{
    sceClibMemset(destination, 0, count);
}

void __aeabi_memclr4(void* destination, size_t count)
{
    sceClibMemset(destination, 0, count);
}

void __aeabi_memclr8(void* destination, size_t count)
{
    sceClibMemset(destination, 0, count);
}

}
