#ifndef LIB_INPUT_H_
#define LIB_INPUT_H_
// The Vita's controls as the DirectInput devices the game looks for: keyboard, mouse and joystick
// (src/port/input.cpp has the layout).
#include <lib/winapp.h>
#include <vector>

namespace win32
{

class Input : public GenericResource
{
public:
    enum Kind { Mouse = 2, Keyboard = 3, Joystick = 4 };    // DIDEVTYPE_*

    struct Object
    {
        x86::reg32  guid;       // first word of its type's GUID
        x86::reg32  type;       // DIDFT_* with the instance number in bits 8-23
        const char* name;       // the game finds objects by these names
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

    // Takes a new reading; the mouse follows a touch one step per call. Guest thread.
    void poll();
    // Since the last poll: an axis position (that of the mouse counts up from the start), or 1 for a button down.
    x86::sreg32 value(const Object& object) const;

    // Reads the controls. Called at each frame and by the message loop.
    static void update();

private:
    Kind    m_kind;
    Axis    m_axes[2] = { { 0, 65535, 0, 10000 }, { 0, 65535, 0, 10000 } };
};

}
#endif
