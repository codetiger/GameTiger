#include <cstring>
#include "engine/applink.h"
#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "hardware/watchdog.h"
#include "pico/stdlib.h"
#include "input.h"
#include "display.h"
#include "picture.h"
#include "platform.h"
#include "ram.h"
#include "spareflash.h"
#include "storage.h"
extern "C" {
#include "tiny386/guestmem.h"
#include "tiny386/host.h"
#include "tiny386/pc.h"
}

namespace x86 { RamPager ram; }

namespace {
x86::Platform platform;
x86::Storage storage;
x86::ProgramFlash spareFlash;
x86::Display display;
x86::Picture picture(display);
PC *pc;

constexpr const char *kTitle = "PC Emulator";
constexpr int kInstructions = 1000; // At once, which takes a few milliseconds
constexpr uint32_t kSyncDelayMs = 1000, kLongestWait = 20000;

class KeyboardSink : public x86::GuestInputSink {
public:
    void key(uint8_t scan, bool pressed) override {
        // The arrows and the keys around them are not those of the number block. This is how
        // tiny386 calls them, starting with Home.
        static constexpr uint8_t extended[] = {102, 103, 104, 0, 105, 0, 106, 0, 107, 108, 109, 110, 111};
        const uint8_t code = scan >= 0x47 && scan <= 0x53 ? extended[scan - 0x47] : 0;
        ps2_put_keycode(pc->kbd, pressed, code ? code : scan);
    }
    void mouse(int8_t x, int8_t y, uint8_t buttons) override { ps2_mouse_event(pc->mouse, x, y, 0, buttons); picture.moved(x, y); }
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
        const int rows = display.rows(), space = keyboard ? kKeyboardLines : kLines, lines = rows < space ? rows : space;
        if (++line_ >= lines) line_ = 0;
        const x86::Display::Cursor cursor = display.cursor();
        // If not all of it fits, the part around the cursor is visible
        const int first = cursor.row >= lines ? cursor.row - lines + 1 : 0;
        const int left = !keyboard || cursor.column < 38 ? 0 : cursor.column < 58 ? 20 : 40; // In steps, as moving draws everything again
        const int count = keyboard ? x86::Display::kColumns / 2 : x86::Display::kColumns;
        const int row = first + line_;
        display.readRow(row, cells_);
        if (cursor.visible && cursor.row == row) cells_[cursor.column] = (cells_[cursor.column] & 0xff) | 0x7000;
        uint32_t hash = 2166136261u + count;
        for (int i = 0; i < count; ++i) hash = (hash ^ cells_[left + i]) * 16777619u;
        if (hash == 0) hash = 1;
        if (hash == shown_[line_]) return false;
        shown_[line_] = hash;
        platform.showText(line_, cells_ + left, keyboard);
        return true;
    }
    static constexpr int kLines = 25;
private:
    static constexpr int kKeyboardLines = x86::Platform::kKeyboardTop / x86::Platform::kLargeTextHeight;
    int line_ = 0;
    uint32_t shown_[kLines]{};
    uint16_t cells_[x86::Display::kColumns];
} screen;

constexpr int kTextLines = 25;

// Draws the pictures of programs with graphics, a few lines at a time
class PictureView {
public:
    void showHints(x86::Hints hints, uint32_t ms) { platform.showHints(hints); messageUntil_ = ms + 2000; hasMessage_ = true; }
    // Returns whether it has drawn something
    bool update(bool keyboard, bool isZoomed, uint32_t ms) {
        const int lines = keyboard ? x86::Platform::kKeyboardTop : x86::Platform::kHeight;
        if (hasMessage_ && (keyboard || static_cast<int32_t>(ms - messageUntil_) >= 0)) { hasMessage_ = false; display.redraw(); }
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
    while (x86::ram.healthy() && pc->shutdown_state != 8) {
        const uint32_t time = time_us_32();
        // Its time follows the instructions, and the real time while it has nothing to do
        if (pc_idle(pc)) pc_wait(pc, time - lastTime < kLongestWait ? time - lastTime : kLongestWait);
        lastTime = time;
        pc_step(pc, kInstructions);

        const uint32_t ms = now();
        if (ms - lastInput >= 10) {
            lastInput = ms;
            const uint8_t current = platform.buttons();
            input.update(current, ms, sink);
            if (current & x86::Select) {
                if (!selectSince) selectSince = ms;
                if (ms - selectSince >= 1500) return;
            } else selectSince = 0;
        }
        ps2_mouse_poll(pc->mouse);
        const bool keyboard = input.mode() == x86::InputMode::Keyboard;
        const bool isText = display.isText(), usesMouse = ps2_mouse_enabled(pc->mouse);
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
            if (isOther) { screen.redraw(); display.redraw(); }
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
        if (pc_idle(pc)) {
            if (isText) for (int i = 0; i < kTextLines; ++i) drew |= screen.update(keyboard);
            if (!drew) sleep_ms(1);
        }
    }
}
}

extern "C" {
uint32_t host_disk_sectors() { return storage.sectors(); }
bool host_disk_read(uint32_t sector, uint8_t *data, uint32_t count) { return storage.read(sector, data, count); }
bool host_disk_write(uint32_t sector, const uint8_t *data, uint32_t count) { return storage.write(sector, data, count); }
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
    platform.showPage(kTitle, storage.diskName(), x86::RamPager::hasFile() ? "Starting" : "Preparing the memory, only this time", {});
    x86::ram.setSpare(&spareFlash);
    // The saved state is only valid for the same version of this program
    const uint32_t id = storage.stamp() ^ x86::programChecksum();
    uint32_t stateSize = 0;
    void *state = pc_state(&stateSize);
    if (!x86::ram.open(id, state, stateSize)) fail("The card needs 530 MB of space");
    guest_init();
    pc = x86::ram.resumed() ? pc_get() : pc_new(storage.isCd() ? PC_CD : storage.isFloppy() ? PC_FLOPPY : PC_HARD_DISK);
    display.attach(pc->vga);
    uint8_t answer = x86::Start;
    while (answer == x86::Start) {
        runGuest();
        if (!x86::ram.healthy()) fail("SD card error");
        const bool isOff = pc->shutdown_state == 8;
        if (storage.isChanged() && !storage.sync()) fail("Cannot write to the SD card");
        if (isOff) { answer = x86::B; break; }
        platform.showPage(kTitle, "Go on from here next time?", "Otherwise the PC starts again", {{"A", "Yes"}, {"B", "No"}, {"Start", "Back to the PC"}});
        answer = waitFor(x86::A | x86::B | x86::Start);
    }

    storage.closeDisk();
    bool okay;
    if (answer & x86::A) {
        platform.showPage(kTitle, "Saving", "Do not switch the console off", {});
        okay = x86::ram.close(state, stateSize, storage.stamp() ^ x86::programChecksum());
    } else okay = x86::ram.close();
    if (!okay) fail("Cannot write to the SD card");
    platform.returnToFirmware();
}
