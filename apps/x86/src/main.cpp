#include <cstring>
#include "engine/applink.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "pico/stdlib.h"
#include "input.h"
#include "machine.h"
#include "picture.h"
#include "platform.h"
#include "ram.h"
#include "spareflash.h"
#include "storage.h"

namespace {
x86::Platform platform;
x86::Storage storage;
x86::RamPager ram;
x86::ProgramFlash spareFlash;
x86::Machine machine(ram, storage);
x86::Picture picture(machine.vga());

constexpr const char *kTitle = "386 Emulator";
constexpr int kInstructions = 1000; // At once, which takes a few milliseconds
constexpr uint32_t kSyncDelayMs = 1000;

class KeyboardSink : public x86::GuestInputSink {
public:
    void key(uint8_t scan, bool pressed) override { machine.key(pressed ? scan : scan | 0x80); }
    void mouse(int8_t x, int8_t y, uint8_t buttons) override { machine.mouse(x, y, buttons); picture.moved(x, y); }
};

uint32_t now() { return to_ms_since_boot(get_absolute_time()); }
void waitForRelease() { while (platform.buttons()) sleep_ms(15); }

// Waits until one of these is pressed
uint8_t waitFor(uint8_t wanted) {
    waitForRelease();
    while (true) {
        const uint8_t pressed = platform.buttons() & wanted;
        if (pressed) return pressed;
        sleep_ms(15);
    }
}

// The firmware goes back to its list of disks
[[noreturn]] void fail(const char *text) {
    storage.closeDisk();
    platform.showPage(kTitle, text, nullptr, {{"B", "Back"}});
    waitFor(x86::A | x86::B | x86::Start | x86::Select);
    platform.returnToFirmware();
}

// Draws the lines that have changed, one at a time
class Screen {
public:
    void redraw() { std::memset(shown_, 0, sizeof(shown_)); }
    // Returns whether it has drawn something
    bool update(bool keyboard) {
        const int lines = keyboard ? kKeyboardLines : x86::Vga::kRows;
        if (++line_ >= lines) line_ = 0;
        const x86::Vga::Cursor cursor = machine.vga().cursor();
        // With the keyboard, only the part around the cursor is visible
        const int first = keyboard && cursor.row >= lines ? cursor.row - lines + 1 : 0;
        const int left = !keyboard || cursor.column < 38 ? 0 : cursor.column < 58 ? 20 : 40; // In steps, as moving draws everything again
        const int count = keyboard ? x86::Vga::kColumns / 2 : x86::Vga::kColumns;
        const int row = first + line_;
        machine.vga().readRow(row, cells_);
        if (cursor.visible && cursor.row == row) cells_[cursor.column] = (cells_[cursor.column] & 0xff) | 0x7000;
        uint32_t hash = 2166136261u + count;
        for (int i = 0; i < count; ++i) hash = (hash ^ cells_[left + i]) * 16777619u;
        if (hash == 0) hash = 1;
        if (hash == shown_[line_]) return false;
        shown_[line_] = hash;
        platform.showText(line_, cells_ + left, keyboard);
        return true;
    }
private:
    static constexpr int kKeyboardLines = x86::Platform::kKeyboardTop / x86::Platform::kLargeTextHeight;
    int line_ = 0;
    uint32_t shown_[x86::Vga::kRows]{};
    uint16_t cells_[x86::Vga::kColumns];
} screen;

// Draws the pictures of programs with graphics, a few lines at a time
class PictureView {
public:
    void showHints(x86::Hints hints, uint32_t ms) { platform.showHints(hints); messageUntil_ = ms + 2000; hasMessage_ = true; }
    // Returns whether it has drawn something
    bool update(bool keyboard, bool isZoomed, uint32_t ms) {
        const int lines = keyboard ? x86::Platform::kKeyboardTop : x86::Platform::kHeight;
        if (hasMessage_ && (keyboard || static_cast<int32_t>(ms - messageUntil_) >= 0)) { hasMessage_ = false; machine.vga().redraw(); }
        if (line_ >= lines) {
            if (ms - lastFrame_ < kFrameMs) return false;
            lastFrame_ = ms;
            picture.show(isZoomed, lines);
            if (!picture.begin()) return false;
            line_ = 0;
        }
        const int end = hasMessage_ ? x86::Platform::kHintsTop : lines;
        for (int drawn = 0; drawn < kLinesAtOnce && line_ < lines; ++line_) {
            if (line_ >= end || !picture.isLineChanged(line_)) continue;
            picture.compose(line_, colors_);
            platform.showLine(line_, colors_);
            ++drawn;
        }
        return true;
    }
private:
    static constexpr uint32_t kFrameMs = 33;
    static constexpr int kLinesAtOnce = 6;
    int line_ = x86::Platform::kHeight;
    uint32_t lastFrame_ = 0, messageUntil_ = 0;
    bool hasMessage_ = false;
    uint16_t colors_[x86::Platform::kWidth];
} pictureView;

// Returns once Select was held, or the machine cannot go on
void runGuest() {
    waitForRelease();
    x86::Input input;
    KeyboardSink sink;
    uint32_t selectSince = 0, lastInput = 0, lastChange = 0, lastTime = time_us_32(), lastWrites = 0;
    bool wasText = true, hadMouse = false;
    int shownState = -1;
    while (!machine.problem()) {
        const uint32_t time = time_us_32();
        machine.run(kInstructions, time - lastTime);
        lastTime = time;

        const uint32_t ms = now();
        if (ms - lastInput >= 10 && !machine.keyboardFull()) {
            lastInput = ms;
            const uint8_t current = platform.buttons();
            input.update(current, ms, sink);
            if (current & x86::Select) {
                if (!selectSince) selectSince = ms;
                if (ms - selectSince >= 1500) return;
            } else selectSince = 0;
        }
        const bool keyboard = input.mode() == x86::InputMode::Keyboard;
        const bool isText = machine.vga().isText(), usesMouse = machine.usesMouse();
        if (usesMouse != hadMouse) input.setMouse(hadMouse = usesMouse, sink);
        if (isText != wasText) {
            // Programs with pictures mostly need the mouse
            if (!isText && usesMouse) input.show(x86::InputMode::Mouse, sink);
            else if (isText && input.mode() == x86::InputMode::Mouse) input.show(x86::InputMode::Keyboard, sink);
            wasText = isText;
            shownState = -1;
            continue;
        }
        const bool isMouse = input.mode() == x86::InputMode::Mouse;
        const int state = static_cast<int>(input.mode()) << 17 | input.hasMouse() << 16 | (keyboard ? input.look() : 0);
        if (state != shownState) {
            const bool isOther = shownState < 0 || (state ^ shownState) >> 17;
            if (isOther) { screen.redraw(); machine.vga().redraw(); }
            shownState = state;
            const char *next = isMouse ? "Arrow keys" : "Keyboard"; // What Select changes to
            if (keyboard) platform.showKeyboard(input);
            else if (isText && isMouse) platform.showStatus({{"Arrows", "Move"}, {"A", "Left click"}, {"B", "Right click"}}, {{"Select", next}, {"Hold Select", "Leave"}});
            else if (isText) platform.showStatus({{"A", "Enter"}, {"B", "Delete"}, {"Start", "Space"}}, {{"Select", next}, {"Hold Select", "Leave"}});
            else if (isOther && isMouse && picture.canZoom()) pictureView.showHints({{"Start", "Zoom"}, {"Select", "Keys"}, {"Hold Select", "Leave"}}, ms);
            else if (isOther) pictureView.showHints({{"Select", next}, {"Hold Select", "Leave"}}, ms);
        }
        bool drew = isText ? screen.update(keyboard) : pictureView.update(keyboard, input.isZoomed(), ms);
        if (storage.isChanged()) {
            // Once the guest has stopped writing for a moment
            if (storage.changes() != lastWrites) { lastWrites = storage.changes(); lastChange = ms; }
            else if (ms - lastChange >= kSyncDelayMs && !storage.sync()) fail("Cannot write to the SD card");
        }
        if (machine.idle()) {
            if (isText) for (int i = 0; i < x86::Vga::kRows; ++i) drew |= screen.update(keyboard);
            if (!drew) sleep_ms(1);
        }
    }
}
}

int main() {
    // The firmware left the id of the chosen disk here, see engine/applink.h
    const uint32_t diskId = watchdog_hw->scratch[2];
    vreg_set_voltage(VREG_VOLTAGE_1_20);
    sleep_ms(1);
    set_sys_clock_khz(266 * 1000, true);
    platform.init();
    if (!storage.mount()) fail("Cannot read the SD card");
    if (!storage.openDisk(diskId)) fail("Cannot open this disk");
    platform.showPage(kTitle, storage.diskName(), "Starting", {});
    ram.setSpare(&spareFlash);
    if (!ram.open(storage.stamp(), true)) fail("Cannot write to the SD card");
    if (ram.resumed()) machine.restore(ram.state());
    else if (!machine.boot()) fail(machine.problem() ? machine.problem() : "SD card error");
    uint8_t answer = x86::Start;
    while (answer == x86::Start) {
        runGuest();
        if (machine.problem()) fail(machine.problem());
        if (storage.isChanged() && !storage.sync()) fail("Cannot write to the SD card");
        platform.showPage(kTitle, "Go on from here next time?", "Otherwise the PC starts again", {{"A", "Yes"}, {"B", "No"}, {"Start", "Back to the PC"}});
        answer = waitFor(x86::A | x86::B | x86::Start);
    }

    storage.closeDisk();
    bool okay;
    if (answer & x86::A) {
        platform.showPage(kTitle, "Saving", "Do not switch the console off", {});
        for (int i = 0; i < 1000 && machine.transferring() && !machine.problem(); ++i) machine.run(kInstructions, 2000);
        machine.save(ram.state());
        okay = ram.close(x86::Machine::stateSize(), storage.stamp());
    } else okay = ram.close();
    if (!okay) fail("Cannot write to the SD card");
    platform.returnToFirmware();
}
