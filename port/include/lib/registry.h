#ifndef LIB_REGISTRY_H_
#define LIB_REGISTRY_H_

#include <lib/winapp.h>
#include <string>
#include <vector>

namespace win32
{

static const x86::reg32 HKEY_CLASSES_ROOT = 0x80000000;
static const x86::reg32 HKEY_CURRENT_USER = 0x80000001;
static const x86::reg32 HKEY_LOCAL_MACHINE = 0x80000002;
static const x86::reg32 HKEY_USERS = 0x80000003;
static const x86::reg32 HKEY_CURRENT_CONFIG = 0x80000005;

namespace registry
{

enum ValueType
{
    REG_NONE    = 0,
    REG_SZ      = 1,
    REG_BINARY  = 3,
    REG_DWORD   = 4
};

struct Key;

void load(const char* path);
Key* root(x86::reg32 handle);
Key* find(Key* parent, const char* path, bool create);
void setValue(Key* key, const std::string& name, x86::reg32 type, const void* data, x86::reg32 size);
void setDefault(Key* key, const std::string& name, x86::reg32 type, const void* data, x86::reg32 size);
bool removeValue(Key* key, const std::string& name);
bool removeKey(Key* parent, const char* path);
bool childName(Key* key, x86::reg32 index, std::string* name);
x86::reg32 query(Key* key, const std::string& name, x86::reg32* type, void* data, x86::reg32* size);

}

class RegistryKey : public GenericResource
{
public:
    explicit RegistryKey(registry::Key* key) : m_key(key) {}
    registry::Key* key() const { return m_key; }

private:
    registry::Key* m_key;
};

}

#endif
