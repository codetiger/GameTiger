#pragma once
#include <stdint.h>

namespace x86 {
enum Button : uint8_t {
    Up = 1u << 0, Down = 1u << 1, Left = 1u << 2, Right = 1u << 3,
    A = 1u << 4, B = 1u << 5, Start = 1u << 6, Select = 1u << 7
};
// Direct: the buttons are keys, and the whole screen is free. Mouse is only there while a
// program uses it.
enum class InputMode : uint8_t { Mouse, Keyboard, Direct };

class GuestInputSink {
public:
    virtual ~GuestInputSink() = default;
    // IBM PC/AT set-1 scan code, with pressed=false for a break event.
    virtual void key(uint8_t scanCode, bool pressed) = 0;
    // Button bits: bit 0 left, bit 1 right.
    virtual void mouse(int8_t dx, int8_t dy, uint8_t buttons) = 0;
};

// A key on the screen. The widths are in halves of a letter key.
struct Key { const char *label, *shifted; uint8_t scan, width; };

class Input {
public:
    static constexpr int kRows = 5, kRowWidth = 28;
    // Codes of the arrows, which have a picture instead of a label, and of the keys that stay
    static constexpr uint8_t kUp = 0x48, kDown = 0x50, kLeft = 0x4b, kRight = 0x4d;
    static constexpr uint8_t kShift = 0x2a, kControl = 0x1d, kAlt = 0x38, kFunction = 0;

    void update(uint8_t buttons, uint32_t nowMs, GuestInputSink &guest);
    InputMode mode() const { return mode_; }
    void show(InputMode mode, GuestInputSink &guest);
    // Whether Select also offers the mouse
    void setMouse(bool isThere, GuestInputSink &guest);
    bool hasMouse() const { return hasMouse_; }
    // Start changes this with the mouse
    bool isZoomed() const { return zoomed_; }
    // The keys of a row from left to right. Fn changes the upper three rows. Returns how many there are.
    int keys(int row, const Key *&keys) const;
    const Key &selected() const;
    bool shift() const { return shift_; }
    // Shift, Ctrl, Alt and Fn stay until the next key
    bool isActive(const Key &key) const;
    // Changes with everything that the keyboard shows. Less than 1 << 16.
    int look() const { return column_ | row_ << 5 | shift_ << 8 | control_ << 9 | alt_ << 10 | function_ << 11; }
private:
    static constexpr uint32_t kRepeatDelay = 450, kRepeatInterval = 90;
    InputMode mode_ = InputMode::Keyboard;
    bool hasMouse_ = false, zoomed_ = false;
    uint8_t previous_ = 0;
    uint8_t row_ = 2, column_ = 13; // Of the selection, which starts in the middle. The column is in the units of the widths.
    uint8_t heldScan_ = 0;
    uint8_t mouseButtons_ = 0;
    bool shift_ = false;
    bool control_ = false;
    bool alt_ = false;
    bool function_ = false;
    uint8_t moveCount_ = 0; // The mouse gets faster
    uint32_t lastMoveMs_ = 0;
    uint32_t nextRepeatMs_ = 0;
    uint8_t heldButton_ = 0; // Of the key that is down
    void press(uint8_t button, uint8_t scan, uint32_t nowMs, GuestInputSink &guest);
    void moveMouse(uint8_t buttons, uint32_t nowMs, GuestInputSink &guest);
    void releaseHeld(GuestInputSink &guest);
    void releaseModifiers(GuestInputSink &guest);
    void moveSelection(uint8_t arrows);
};
}
