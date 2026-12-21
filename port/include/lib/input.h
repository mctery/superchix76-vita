#ifndef LIB_INPUT_H_
#define LIB_INPUT_H_
#include <lib/winapp.h>
#include <vector>

namespace win32
{

class Input : public GenericResource
{
public:
    enum Kind { Mouse = 2, Keyboard = 3, Joystick = 4 };

    struct Object
    {
        x86::reg32  guid;
        x86::reg32  type;
        const char* name;
    };
    struct Axis
    {
        x86::sreg32 minimum, maximum;
        x86::reg32  deadZone, saturation;
    };

    explicit Input(Kind kind);

    Kind kind() const                           { return m_kind; }
    const char* name() const;
    const std::vector<Object>& objects() const;
    Axis& axis(x86::reg32 instance)             { return m_axes[instance & 1]; }

    void poll();
    x86::sreg32 value(const Object& object) const;

    static void update();

private:
    Kind    m_kind;
    Axis    m_axes[2] = { { 0, 65535, 0, 10000 }, { 0, 65535, 0, 10000 } };
};

}
#endif
