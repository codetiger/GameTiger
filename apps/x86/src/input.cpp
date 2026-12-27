#include "input.h"

namespace x86 {
namespace {
// Each row is as wide as the others, and the letters are right below each other, so that the
// selection moves in straight lines
constexpr Key numbers[] = {{"Esc", "Esc", 0x01, 4}, {"1", "!", 0x02, 2}, {"2", "@", 0x03, 2}, {"3", "#", 0x04, 2}, {"4", "$", 0x05, 2}, {"5", "%", 0x06, 2},
    {"6", "^", 0x07, 2}, {"7", "&", 0x08, 2}, {"8", "*", 0x09, 2}, {"9", "(", 0x0a, 2}, {"0", ")", 0x0b, 2}, {"-", "_", 0x0c, 2}, {"=", "+", 0x0d, 2}};
constexpr Key upper[] = {{"Tab", "Tab", 0x0f, 4}, {"q", "Q", 0x10, 2}, {"w", "W", 0x11, 2}, {"e", "E", 0x12, 2}, {"r", "R", 0x13, 2}, {"t", "T", 0x14, 2},
    {"y", "Y", 0x15, 2}, {"u", "U", 0x16, 2}, {"i", "I", 0x17, 2}, {"o", "O", 0x18, 2}, {"p", "P", 0x19, 2}, {"[", "{", 0x1a, 2}, {"]", "}", 0x1b, 2}};
constexpr Key middle[] = {{"Ctrl", "Ctrl", Input::kControl, 4}, {"a", "A", 0x1e, 2}, {"s", "S", 0x1f, 2}, {"d", "D", 0x20, 2}, {"f", "F", 0x21, 2}, {"g", "G", 0x22, 2},
    {"h", "H", 0x23, 2}, {"j", "J", 0x24, 2}, {"k", "K", 0x25, 2}, {"l", "L", 0x26, 2}, {";", ":", 0x27, 2}, {"'", "\"", 0x28, 2}, {"\\", "|", 0x2b, 2}};
constexpr Key lower[] = {{"Shift", "Shift", Input::kShift, 4}, {"z", "Z", 0x2c, 2}, {"x", "X", 0x2d, 2}, {"c", "C", 0x2e, 2}, {"v", "V", 0x2f, 2}, {"b", "B", 0x30, 2},
    {"n", "N", 0x31, 2}, {"m", "M", 0x32, 2}, {",", "<", 0x33, 2}, {".", ">", 0x34, 2}, {"/", "?", 0x35, 2}, {"Up", "Up", Input::kUp, 2}, {"`", "~", 0x29, 2}};
constexpr Key bottom[] = {{"Fn", "Fn", Input::kFunction, 4}, {"Alt", "Alt", Input::kAlt, 4}, {"Space", "Space", 0x39, 14},
    {"Left", "Left", Input::kLeft, 2}, {"Down", "Down", Input::kDown, 2}, {"Right", "Right", Input::kRight, 2}};
// While Fn is active
constexpr Key lowFunctions[] = {{"Esc", "Esc", 0x01, 4},
    {"F1", "F1", 0x3b, 4}, {"F2", "F2", 0x3c, 4}, {"F3", "F3", 0x3d, 4}, {"F4", "F4", 0x3e, 4}, {"F5", "F5", 0x3f, 4}, {"F6", "F6", 0x40, 4}};
constexpr Key highFunctions[] = {{"Tab", "Tab", 0x0f, 4},
    {"F7", "F7", 0x41, 4}, {"F8", "F8", 0x42, 4}, {"F9", "F9", 0x43, 4}, {"F10", "F10", 0x44, 4}, {"F11", "F11", 0x57, 4}, {"F12", "F12", 0x58, 4}};
constexpr Key places[] = {{"Ctrl", "Ctrl", Input::kControl, 4},
    {"Ins", "Ins", 0x52, 4}, {"Del", "Del", 0x53, 4}, {"Home", "Home", 0x47, 4}, {"End", "End", 0x4f, 4}, {"PgUp", "PgUp", 0x49, 4}, {"PgDn", "PgDn", 0x51, 4}};

struct Row { const Key *keys; int count; };
template <int N> constexpr Row makeRow(const Key (&keys)[N]) { return {keys, N}; }
constexpr Row rows[Input::kRows] = {makeRow(numbers), makeRow(upper), makeRow(middle), makeRow(lower), makeRow(bottom)};
constexpr Row functionRows[] = {makeRow(lowFunctions), makeRow(highFunctions), makeRow(places)};
constexpr uint8_t kArrows = Up | Down | Left | Right;
}
int Input::keys(int row, const Key *&keys) const {
    const Row &found = function_ && row < 3 ? functionRows[row] : rows[row];
    keys = found.keys;
    return found.count;
}
const Key &Input::selected() const {
    const Key *key;
    keys(row_, key);
    for (int end = key->width; column_ >= end; end += key->width) ++key;
    return *key;
}
bool Input::isActive(const Key &key) const {
    return key.scan == kShift ? shift_ : key.scan == kControl ? control_ : key.scan == kAlt ? alt_ : key.scan == kFunction && function_;
}

// Another key can only follow after this one is released
void Input::press(uint8_t button, uint8_t scan, uint32_t nowMs, GuestInputSink &guest) {
    releaseHeld(guest);
    heldScan_ = scan;
    heldButton_ = button;
    nextRepeatMs_ = nowMs + kRepeatDelay;
    guest.key(scan, true);
}
void Input::releaseHeld(GuestInputSink &guest) {
    if (heldScan_) { guest.key(heldScan_, false); heldScan_ = 0; heldButton_ = 0; }
}
void Input::releaseModifiers(GuestInputSink &guest) {
    if (shift_) guest.key(kShift, false);
    if (control_) guest.key(kControl, false);
    if (alt_) guest.key(kAlt, false);
    shift_ = control_ = alt_ = function_ = false;
}
void Input::moveSelection(uint8_t arrows) {
    // The column stays, also on the way over a wide key
    if (arrows & Up) row_ = (row_ + kRows - 1) % kRows;
    if (arrows & Down) row_ = (row_ + 1) % kRows;
    if (!(arrows & (Left | Right))) return;
    const Key *key;
    keys(row_, key);
    int start = 0;
    while (column_ >= start + key->width) start += key++->width;
    // To the key next to it, around the ends
    const int next = arrows & Left ? (start + kRowWidth - 1) % kRowWidth : (start + key->width) % kRowWidth;
    keys(row_, key);
    for (start = 0; next >= start + key->width; ++key) start += key->width;
    column_ = start + key->width / 2;
}

void Input::show(InputMode mode, GuestInputSink &guest) {
    releaseHeld(guest);
    releaseModifiers(guest);
    if (mouseButtons_) { mouseButtons_ = 0; guest.mouse(0, 0, 0); }
    mode_ = mode;
}
void Input::setMouse(bool isThere, GuestInputSink &guest) {
    hasMouse_ = isThere;
    if (!isThere && mode_ == InputMode::Mouse) show(InputMode::Keyboard, guest);
}
// Starts slowly, to reach small things, and gets faster
void Input::moveMouse(uint8_t buttons, uint32_t nowMs, GuestInputSink &guest) {
    const uint8_t state = (buttons & A ? 1 : 0) | (buttons & B ? 2 : 0), arrows = buttons & kArrows;
    int x = 0, y = 0;
    if (!arrows) moveCount_ = 0;
    else if (moveCount_ == 0 || nowMs - lastMoveMs_ >= 20) {
        const int step = 1 + moveCount_ / 8;
        x = (arrows & Right ? step : 0) - (arrows & Left ? step : 0);
        y = (arrows & Down ? step : 0) - (arrows & Up ? step : 0);
        if (moveCount_ < 40) ++moveCount_;
        lastMoveMs_ = nowMs;
    }
    if (x || y || state != mouseButtons_) { mouseButtons_ = state; guest.mouse(x, y, state); }
}

void Input::update(uint8_t buttons, uint32_t nowMs, GuestInputSink &guest) {
    const uint8_t pressed = buttons & ~previous_;
    const uint8_t released = previous_ & ~buttons;
    if (pressed & Select) {
        show(mode_ == InputMode::Direct ? InputMode::Keyboard : mode_ == InputMode::Keyboard && hasMouse_ ? InputMode::Mouse : InputMode::Direct, guest);
        lastMoveMs_ = nowMs;
        previous_ = buttons;
        return;
    }
    if (heldScan_) {
        if (released & heldButton_) {
            releaseHeld(guest);
            releaseModifiers(guest);
        } else if (static_cast<int32_t>(nowMs - nextRepeatMs_) >= 0) {
            guest.key(heldScan_, true);
            nextRepeatMs_ = nowMs + kRepeatInterval;
        }
    }
    if (mode_ == InputMode::Mouse) {
        if (pressed & Start) zoomed_ = !zoomed_;
        moveMouse(buttons, nowMs, guest);
    } else if (mode_ == InputMode::Direct) {
        constexpr uint8_t keys[] = {0x48, 0x50, 0x4b, 0x4d, 0x1c, 0x0e, 0x39}; // In the order of the buttons
        for (int i = 0; i < 7; ++i) if (pressed & 1u << i) press(1u << i, keys[i], nowMs, guest);
    } else {
        if (pressed & kArrows) {
            moveSelection(pressed);
            lastMoveMs_ = nowMs + kRepeatDelay;
        } else if (buttons & kArrows && static_cast<int32_t>(nowMs - lastMoveMs_) >= 0) {
            moveSelection(buttons);
            lastMoveMs_ = nowMs + kRepeatInterval;
        }
        if (pressed & A) {
            const uint8_t scan = selected().scan;
            bool *modifier = scan == kShift ? &shift_ : scan == kControl ? &control_ : scan == kAlt ? &alt_ : nullptr;
            if (scan == kFunction) function_ = !function_;
            else if (modifier) { *modifier = !*modifier; guest.key(scan, *modifier); }
            else press(A, scan, nowMs, guest);
        }
        if (pressed & B) press(B, 0x0e, nowMs, guest);
        if (pressed & Start) press(Start, 0x1c, nowMs, guest);
    }
    previous_ = buttons;
}
}
