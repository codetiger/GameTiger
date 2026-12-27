#include "machine.h"
#include <cstring>

namespace x86 {
namespace {
constexpr uint32_t kTimerRate = 1193182;
constexpr uint16_t kMemoryKB = 640, kExtendedKB = (RamPager::kSize >> 10) - 1024;
enum : uint8_t { TIMER_IRQ = 0, KEYBOARD_IRQ = 1, CASCADE_IRQ = 2, MOUSE_IRQ = 12 };

// Of the keys with the codes 1 to 57, without and with shift
constexpr char kPlain[] = "\x1b" "1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./\0*\0 ";
constexpr char kShifted[] = "\x1b" "!@#$%^&*()_+\b\0QWERTYUIOP{}\r\0ASDFGHJKL:\"~\0|ZXCVBNM<>?\0*\0 ";
static_assert(sizeof(kPlain) == 58 && sizeof(kShifted) == 58);
alignas(4) uint8_t sectorBuffer[4096];
constexpr uint8_t kAtaReady = 0x50, kAtaData = 0x58, kAtaError = 0x51;

// Of the keys from F1 (3Bh) to F12 (58h): the code with control. The keys on the keypad are only
// used as the arrows and those around them.
uint8_t controlCode(uint8_t key) {
    static constexpr uint8_t kPad[] = {0x77, 0x8d, 0x84, 0x8e, 0x73, 0x8f, 0x74, 0x90, 0x75, 0x91, 0x76, 0x92, 0x93}; // From 47h
    if (key <= 0x44) return key + 0x23;
    if (key >= 0x47 && key <= 0x53) return kPad[key - 0x47];
    return key == 0x57 || key == 0x58 ? key + 0x32 : 0;
}

uint8_t toBcd(uint32_t value) { return value / 10 << 4 | value % 10; }
}

// ---- Interrupt controllers ----

// The most important request that may interrupt the current one, or -1
int Machine::pending(const Pic &pic) const {
    const uint8_t waiting = pic.request & ~pic.mask;
    for (int i = 0; i < 8; ++i) {
        if (pic.service & 1 << i) return -1;
        if (waiting & 1 << i) return i;
    }
    return -1;
}
void Machine::updateInterrupts() {
    if (pending(pics_[1]) >= 0) pics_[0].request |= 1 << CASCADE_IRQ;
    else pics_[0].request &= ~(1 << CASCADE_IRQ);
    cpu_.setInterrupt(pending(pics_[0]) >= 0);
}
void Machine::request(uint8_t line) {
    pics_[line >> 3].request |= 1 << (line & 7);
    updateInterrupts();
}
uint8_t Machine::acknowledge() {
    uint8_t number = pics_[0].base + 7; // If the request is gone
    for (int i = 0; i < 2; ++i) {
        Pic &pic = pics_[i];
        const int line = pending(pic);
        if (line < 0) { number = pic.base + 7; break; }
        pic.service |= 1 << line;
        pic.request &= ~(1 << line);
        number = pic.base + line;
        if (line != CASCADE_IRQ || i == 1) break;
    }
    updateInterrupts();
    return number;
}
void Machine::picOut(Pic &pic, bool isData, uint8_t value) {
    if (!isData && value & 0x10) { // Starts over
        pic = Pic();
        pic.mask = 0;
        pic.step = 1;
        pic.needsLast = value & 1;
    } else if (isData && pic.step) {
        if (pic.step == 1) pic.base = value & 0xf8;
        if (++pic.step > (pic.needsLast ? 3 : 2)) pic.step = 0;
    } else if (isData) pic.mask = value;
    else if (value & 8) { if (value & 2) pic.readsService = value & 1; }
    else if (value & 0x20) {
        if (value & 0x40) pic.service &= ~(1 << (value & 7));
        else pic.service &= pic.service - 1; // The most important one
    }
    updateInterrupts();
}

// ---- Timer and keyboard ----

void Machine::advance(uint32_t microseconds) {
    if (microseconds > 200000) microseconds = 200000; // The console was busy with something else
    const uint64_t time = static_cast<uint64_t>(microseconds) * kTimerRate + fraction_;
    const uint32_t ticks = time / 1000000;
    fraction_ = time - static_cast<uint64_t>(ticks) * 1000000;
    clockFraction_ += microseconds;
    if (clockFraction_ >= 1000000) { clockFraction_ -= 1000000; ++clock_; }
    for (int i = 0; i < 3; ++i) {
        Timer &timer = timers_[i];
        timer.position += ticks;
        if (timer.position < timer.reload) continue;
        if (i == 0) request(TIMER_IRQ);
        timer.position %= timer.reload;
    }
}
void Machine::nextKey() {
    if (keyReady_) return;
    if (keyCount_ == 0) { nextMouse(); return; }
    isMouseData_ = false;
    keyData_ = keys_[keyStart_];
    keyStart_ = (keyStart_ + 1) % kKeys;
    --keyCount_;
    keyReady_ = true;
    if (keyMode_ & 1) request(KEYBOARD_IRQ);
}
// The mouse shares the port of the keyboard. Its movement adds up until the last one was read.
void Machine::nextMouse() {
    if (keyMode_ & 0x20) return;
    if (mouseCount_ == 0) {
        if (!mouseReports_ || (mouseX_ == 0 && mouseY_ == 0 && mouseButtons_ == mouseSentButtons_)) return;
        const auto part = [](int &value) { const int now = value > 255 ? 255 : value < -255 ? -255 : value; value -= now; return now; };
        const int x = part(mouseX_), y = part(mouseY_);
        mouseSentButtons_ = mouseButtons_;
        answerMouse(8 | mouseButtons_ | (x < 0 ? 0x10 : 0) | (y < 0 ? 0x20 : 0));
        answerMouse(x);
        answerMouse(y);
    }
    keyData_ = mouseData_[0];
    --mouseCount_;
    std::memmove(mouseData_, mouseData_ + 1, mouseCount_);
    keyReady_ = isMouseData_ = true;
    if (keyMode_ & 2) request(MOUSE_IRQ);
}
void Machine::answerMouse(uint8_t value) { if (mouseCount_ < sizeof(mouseData_)) mouseData_[mouseCount_++] = value; }
void Machine::mouse(int x, int y, uint8_t buttons) {
    if (!mouseReports_) return;
    mouseX_ += x;
    mouseY_ -= y; // Upwards
    mouseButtons_ = buttons;
}
void Machine::mouseOut(uint8_t value) {
    answerMouse(0xfa);
    if (mouseParameter_) { mouseParameter_ = 0; return; }
    switch (value) {
        case 0xff: answerMouse(0xaa); answerMouse(0); mouseReports_ = false; break;
        case 0xf6: mouseReports_ = false; break;
        case 0xf4: mouseReports_ = true; mouseX_ = mouseY_ = 0; break;
        case 0xf5: mouseReports_ = false; break;
        case 0xf2: answerMouse(0); break;
        case 0xe9: answerMouse(mouseReports_ ? 0x20 : 0); answerMouse(2); answerMouse(100); break;
        case 0xe8: case 0xf3: mouseParameter_ = value; break;
        default: break;
    }
}
void Machine::key(uint8_t scanCode) {
    if (keyCount_ == kKeys) return;
    keys_[(keyStart_ + keyCount_++) % kKeys] = scanCode;
}

void Machine::run(int instructions, uint32_t microseconds) {
    if (problem_) return;
    if (restarts_ || cpu_.isShutDown()) { boot(); return; }
    advance(microseconds);
    nextKey();
    cpu_.run(instructions);
    if (!ram_.healthy()) problem_ = "SD card error";
}

// ---- Ports ----

uint8_t Machine::in(uint16_t port) {
    switch (port) {
        case 0x20: case 0xa0: { const Pic &pic = pics_[port >> 7]; return pic.readsService ? pic.service : pic.request; }
        case 0x21: case 0xa1: return pics_[port >> 7].mask;
        case 0x40: case 0x41: case 0x42: {
            Timer &timer = timers_[port - 0x40];
            uint16_t count = timer.isLatched ? timer.latch : timer.reload - timer.position;
            const bool high = timer.access == 2 || (timer.access == 3 && timer.high);
            if (timer.access == 3) timer.high = !timer.high;
            if (timer.access != 3 || high) timer.isLatched = false;
            return high ? count >> 8 : count;
        }
        case 0x60: {
            keyReady_ = false;
            return keyData_;
        }
        case 0x61: port61_ ^= 0x10; return port61_; // The refresh of the memory
        case 0x64: return 0x14 | (keyReady_ ? isMouseData_ ? 0x21 : 1 : 0);
        case 0x71: return cmosIndex_ == 0x0a ? 0x26 | (++statusReads_ & 1) << 7 : cmos(cmosIndex_); // Some wait for the next second
        case 0x92: return cpu_.a20() ? 2 : 0;
        case 0x1f0: case 0x1f1: case 0x1f2: case 0x1f3: case 0x1f4: case 0x1f5: case 0x1f6: case 0x1f7: return hasAta() ? ataIn(port & 7) : 0xff;
        case 0x3f6: return !hasAta() ? 0xff : ata_.select & 0x10 ? 0 : ata_.status;
        default: return Vga::hasPort(port) ? vga_.in(port) : 0xff;
    }
}
void Machine::out(uint16_t port, uint8_t value) {
    switch (port) {
        case 0x20: case 0x21: case 0xa0: case 0xa1: picOut(pics_[port >> 7], port & 1, value); break;
        case 0x40: case 0x41: case 0x42: {
            Timer &timer = timers_[port - 0x40];
            uint32_t reload;
            if (timer.access == 3 && !timer.writesHigh) { timer.low = value; timer.writesHigh = true; break; }
            if (timer.access == 3) reload = value << 8 | timer.low;
            else reload = timer.access == 2 ? value << 8 : value;
            timer.writesHigh = false;
            timer.reload = reload ? reload : 0x10000;
            timer.position = 0;
            break;
        }
        case 0x43: {
            if (value >> 6 == 3) break;
            Timer &timer = timers_[value >> 6];
            if (value & 0x30) {
                timer.access = value >> 4 & 3;
                timer.mode = value >> 1 & 7;
                timer.high = timer.writesHigh = timer.isLatched = false;
            } else if (!timer.isLatched) {
                timer.latch = timer.reload - timer.position;
                timer.isLatched = true;
                timer.high = false;
            }
            break;
        }
        case 0x60: keyboardOut(value); break;
        case 0x61: port61_ = value; break;
        case 0x64:
            keyCommand_ = 0;
            switch (value) {
                case 0x60: case 0xd1: case 0xd3: case 0xd4: keyCommand_ = value; break; // The next byte is for the controller
                case 0x20: answerKey(keyMode_); break;
                case 0xa7: keyMode_ |= 0x20; break;
                case 0xa8: keyMode_ &= ~0x20; break;
                case 0xa9: answerKey(0); break; // The mouse works
                case 0xaa: answerKey(0x55); break;
                case 0xab: answerKey(0); break;
                case 0xd0: answerKey(cpu_.a20() ? 3 : 1); break;
                case 0xfe: restarts_ = true; break;
                default: break;
            }
            break;
        case 0x92: cpu_.setA20(value & 2); if (value & 1) restarts_ = true; break;
        case 0x1f0: case 0x1f1: case 0x1f2: case 0x1f3: case 0x1f4: case 0x1f5: case 0x1f6: case 0x1f7: if (hasAta()) ataOut(port & 7, value); break;
        case 0x3f6:
            if (ata_.control & 4 && !(value & 4)) { // After a reset
                ata_.count = ata_.sector = ata_.error = 1;
                ata_.low = ata_.high = ata_.select = 0;
                ata_.status = kAtaReady;
                ataLeft_ = 0;
            }
            ata_.control = value;
            break;
        case 0x70: cmosIndex_ = value & 0x7f; break;
        default: if (Vga::hasPort(port)) vga_.out(port, value); break;
    }
}

// The keyboard answers to commands, such as for its lights
void Machine::keyboardOut(uint8_t value) {
    if (keyCommand_) {
        if (keyCommand_ == 0x60) keyMode_ = value;
        else if (keyCommand_ == 0xd4) mouseOut(value);
        else if (keyCommand_ == 0xd3) answerMouse(value);
        else if (keyCommand_ == 0xd1) { cpu_.setA20(value & 2); if (!(value & 1)) restarts_ = true; }
        keyCommand_ = 0;
        return;
    }
    if (value == 0xee) { key(0xee); return; }
    key(0xfa);
    if (keyParameter_) { keyParameter_ = 0; return; }
    if (value == 0xed || value == 0xf0 || value == 0xf3) keyParameter_ = value;
    else if (value == 0xf2) { key(0xab); key(0x41); }
    else if (value == 0xff) key(0xaa);
}
void Machine::answerKey(uint8_t value) {
    keyData_ = value;
    keyReady_ = true;
    isMouseData_ = false;
}

// The clock starts at 00:00 on January 1, 2026, as the console has none
uint8_t Machine::cmos(uint8_t index) const {
    static constexpr uint8_t kDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    uint32_t day = clock_ / 86400;
    const uint8_t weekday = (day + 4) % 7 + 1;
    int month = 0;
    while (month < 11 && day >= kDays[month]) day -= kDays[month++];
    switch (index) {
        case 0x00: return toBcd(clock_ % 60);
        case 0x02: return toBcd(clock_ / 60 % 60);
        case 0x04: return toBcd(clock_ / 3600 % 24);
        case 0x06: return weekday;
        case 0x07: return toBcd(day + 1);
        case 0x08: return toBcd(month + 1);
        case 0x09: return 0x26;
        case 0x0b: return 2;
        case 0x0d: return 0x80;
        case 0x12: return hasAta() ? 0xf0 : 0;
        case 0x14: return hasAta() ? 0x20 : 0x21;
        case 0x15: return kMemoryKB & 0xff;
        case 0x16: return kMemoryKB >> 8;
        case 0x17: case 0x30: return kExtendedKB & 0xff;
        case 0x18: case 0x31: return kExtendedKB >> 8;
        case 0x19: return hasAta() ? 47 : 0;
        case 0x32: return 0x20;
        default: return 0;
    }
}

// ---- Disk controller ----

uint16_t Machine::in16(uint16_t port) {
    if (port != 0x1f0 || !hasAta()) return Bus::in16(port);
    if (ata_.status != kAtaData || ata_.isWrite) return 0xffff;
    const uint16_t value = sectorBuffer[ataPosition_] | sectorBuffer[ataPosition_ + 1] << 8;
    ataPosition_ += 2;
    if (!(ataPosition_ & 511)) ataFinishSector();
    return value;
}
void Machine::out16(uint16_t port, uint16_t value) {
    if (port != 0x1f0 || !hasAta()) { Bus::out16(port, value); return; }
    if (ata_.status != kAtaData || !ata_.isWrite) return;
    sectorBuffer[ataPosition_] = value;
    sectorBuffer[ataPosition_ + 1] = value >> 8;
    ataPosition_ += 2;
    if (!(ataPosition_ & 511)) ataFinishSector();
}
uint8_t Machine::ataIn(uint8_t index) {
    if (ata_.select & 0x10 && index != 6) return 0; // There is only one disk
    switch (index) {
        case 1: return ata_.error;
        case 2: return ata_.count;
        case 3: return ata_.sector;
        case 4: return ata_.low;
        case 5: return ata_.high;
        case 6: return ata_.select | 0xa0;
        case 7:
            pics_[1].request &= ~(1 << 6);
            updateInterrupts();
            return ata_.status;
        default: return in16(0x1f0);
    }
}
void Machine::ataOut(uint8_t index, uint8_t value) {
    switch (index) {
        case 0: out16(0x1f0, value); break;
        case 1: ata_.features = value; break;
        case 2: ata_.count = value; break;
        case 3: ata_.sector = value; break;
        case 4: ata_.low = value; break;
        case 5: ata_.high = value; break;
        case 6: ata_.select = value; break;
        default: if (!(ata_.select & 0x10)) ataCommand(value); break;
    }
}
void Machine::ataDone(uint8_t error) {
    ata_.error = error;
    ata_.status = error ? kAtaError : kAtaReady;
    ataLeft_ = 0;
    ataInterrupt();
}
void Machine::ataCommand(uint8_t command) {
    const uint32_t cylinder = ata_.high << 8 | ata_.low, head = ata_.select & 15;
    ataLeft_ = ata_.count ? ata_.count : 256;
    ataSector_ = ata_.select & 0x40 ? head << 24 | cylinder << 8 | ata_.sector : (cylinder * ata_.heads + head) * ata_.sectors + ata_.sector - 1;
    ataPosition_ = ataEnd_ = 0;
    ata_.error = 0;
    if (command >> 4 == 1 || command >> 4 == 7) { ataDone(0); return; } // Moves the head
    switch (command) {
        case 0x20: case 0x21: case 0x30: case 0x31: case 0x40: case 0x41:
            if (ataSector_ >= disk_.sectors() || ataLeft_ > disk_.sectors() - ataSector_) { ataDone(0x10); break; }
            if (command >= 0x40) { ataDone(0); break; }
            ata_.isWrite = command >= 0x30;
            if (ata_.isWrite) {
                ataEnd_ = (ataLeft_ < 8 ? ataLeft_ : 8) * 512;
                ata_.status = kAtaData;
            } else ataFill();
            break;
        case 0x90: ata_.error = 1; ata_.status = kAtaReady; ataInterrupt(); break;
        case 0x91: ata_.heads = head + 1; ata_.sectors = ata_.count; ataDone(0); break;
        case 0xec: ataIdentify(); break;
        case 0xe5: ata_.count = 0xff; ataDone(0); break;
        case 0xe0: case 0xe1: case 0xe2: case 0xe3: case 0xe7: case 0xef: ataDone(0); break;
        default: ataDone(4); break;
    }
}
// Reads several sectors at once from the card, but the guest gets one at a time
void Machine::ataFill() {
    const uint32_t count = ataLeft_ < 8 ? ataLeft_ : 8;
    if (!disk_.read(ataSector_, sectorBuffer, count)) { ataDone(0x40); return; }
    ataSector_ += count;
    ataPosition_ = 0;
    ataEnd_ = count * 512;
    ata_.status = kAtaData;
    ataInterrupt();
}
void Machine::ataFinishSector() {
    --ataLeft_;
    if (ata_.isWrite) {
        if (ataPosition_ == ataEnd_) {
            const uint32_t count = ataEnd_ / 512;
            if (!disk_.write(ataSector_, sectorBuffer, count)) { ataDone(0x10); return; }
            ataSector_ += count;
            ataPosition_ = 0;
            ataEnd_ = (ataLeft_ < 8 ? ataLeft_ : 8) * 512;
        }
        if (ataLeft_ == 0) ata_.status = kAtaReady;
        ataInterrupt();
    } else if (ataLeft_ == 0) ata_.status = kAtaReady;
    else if (ataPosition_ == ataEnd_) ataFill();
    else ataInterrupt();
}
void Machine::ataIdentify() {
    std::memset(sectorBuffer, 0, 512);
    const auto set = [](int index, uint16_t value) { sectorBuffer[index * 2] = value; sectorBuffer[index * 2 + 1] = value >> 8; };
    const auto setText = [](int index, const char *text, int size) {
        for (int i = 0; i < size; ++i) sectorBuffer[index * 2 + (i ^ 1)] = *text ? *text++ : ' ';
    };
    const uint32_t count = disk_.sectors(), cylinders = count / (16 * 63);
    const uint16_t shown = cylinders > 16383 ? 16383 : cylinders;
    set(0, 0x40);
    set(1, shown); set(3, 16); set(6, 63);
    setText(10, "1", 20); setText(23, "1", 8); setText(27, "GameTiger SD card", 40);
    set(49, 0x200); // Can count its sectors
    set(53, 1);
    set(54, shown); set(55, 16); set(56, 63);
    set(57, shown * 1008); set(58, shown * 1008u >> 16);
    set(60, count); set(61, count >> 16);
    ata_.isWrite = 0;
    ataLeft_ = 1;
    ataEnd_ = 512;
    ata_.status = kAtaData;
    ataInterrupt();
}

// ---- Starting ----

struct Machine::State {
    Cpu::State cpu;
    Pic pics[2];
    Timer timers[3];
    uint8_t keyMode, port61, cmosIndex, mouseReports;
    Ata ata;
    uint32_t clock;
};
uint32_t Machine::stateSize() {
    static_assert(sizeof(State) <= RamPager::kStateSize);
    return sizeof(State);
}
void Machine::save(void *target) {
    vga_.save();
    State state{};
    state.cpu = cpu_.state();
    for (int i = 0; i < 2; ++i) state.pics[i] = pics_[i];
    for (int i = 0; i < 3; ++i) state.timers[i] = timers_[i];
    state.keyMode = keyMode_; state.clock = clock_; state.ata = ata_; state.port61 = port61_; state.cmosIndex = cmosIndex_; state.mouseReports = mouseReports_;
    std::memcpy(target, &state, sizeof(state));
}
void Machine::restore(const void *source) {
    State state;
    std::memcpy(&state, source, sizeof(state));
    findGeometry();
    cpu_.setState(state.cpu);
    for (int i = 0; i < 2; ++i) pics_[i] = state.pics[i];
    for (int i = 0; i < 3; ++i) timers_[i] = state.timers[i];
    // A transfer that was going on cannot, but systems try it again after a while
    ata_ = state.ata;
    ata_.status = kAtaReady;
    ataLeft_ = 0;
    keyMode_ = state.keyMode; clock_ = state.clock; port61_ = state.port61; cmosIndex_ = state.cmosIndex; mouseReports_ = state.mouseReports;
    keyReady_ = false;
    vga_.restore();
    updateInterrupts();
}

void Machine::setGeometry(uint32_t heads, uint32_t sectorsPerTrack) {
    heads_ = heads;
    sectorsPerTrack_ = sectorsPerTrack;
    const uint32_t size = heads * sectorsPerTrack, cylinders = (disk_.sectors() + size - 1) / size;
    cylinders_ = cylinders > 1024 ? 1024 : cylinders;
}
// The system of a disk only works with the geometry that it was installed with. The table of
// partitions has the last sector of each in both ways, which gives it away.
bool Machine::findPartitionGeometry() {
    if (!disk_.read(0, sectorBuffer, 1) || sectorBuffer[510] != 0x55 || sectorBuffer[511] != 0xaa) return false;
    for (const uint8_t *entry = sectorBuffer + 446; entry < sectorBuffer + 510; entry += 16) {
        auto number = [&](int at) { return entry[at] | entry[at + 1] << 8 | entry[at + 2] << 16 | static_cast<uint32_t>(entry[at + 3]) << 24; };
        const uint32_t heads = entry[5] + 1, sectorsPerTrack = entry[6] & 63, start = number(8), last = start + number(12) - 1;
        if (entry[4] == 0 || heads == 1 || heads > 255 || sectorsPerTrack == 0 || last < start || last >= disk_.sectors()) continue;
        auto isAt = [&](int at, uint32_t sector) {
            const uint32_t cylinder = entry[at + 2] | (entry[at + 1] & 0xc0) << 2;
            return (cylinder * heads + entry[at]) * sectorsPerTrack + (entry[at + 1] & 63) - 1 == sector;
        };
        // Past the cylinder 1023, only the start is useful
        if (!isAt(1, start) || (!isAt(5, last) && last / (heads * sectorsPerTrack) < 1023)) continue;
        setGeometry(heads, sectorsPerTrack);
        return true;
    }
    return false;
}

void Machine::findGeometry() {
    const uint32_t count = disk_.sectors();
    drive_ = 0;
    heads_ = 2;
    cylinders_ = 80;
    switch (count) { // Floppy disks
        case 720: sectorsPerTrack_ = 9; cylinders_ = 40; return;
        case 1440: sectorsPerTrack_ = 9; return;
        case 2400: sectorsPerTrack_ = 15; return;
        case 2880: sectorsPerTrack_ = 18; return;
        case 5760: sectorsPerTrack_ = 36; return;
        default: break;
    }
    drive_ = 0x80;
    heads_ = 16;
    sectorsPerTrack_ = 63;
    if (findPartitionGeometry()) return;
    // Larger disks have more heads, as there can only be 1024 cylinders
    while (heads_ < 128 && count / (heads_ * 63) > 1024) heads_ *= 2;
    if (count / (heads_ * 63) > 1024) heads_ = 255;
    setGeometry(heads_, 63);
}

// Each interrupt of the BIOS is a short piece of code, with an instruction that calls
// the function bios below
void Machine::writeBios() {
    for (int i = 0; i < 256; ++i) {
        ram_.write16(i * 4, kStubs + (i < 0x20 ? i * 8 : 0x100));
        ram_.write16(i * 4 + 2, kBiosSegment);
    }
    for (int i = 0; i < 0x20; ++i) {
        const uint32_t stub = kBios + kStubs + i * 8;
        ram_.write8(stub, 0x0f);
        ram_.write8(stub + 1, 0xff);
        ram_.write8(stub + 2, i);
        // The timer also calls the interrupt for programs
        const uint8_t timer[] = {0xcd, 0x1c, 0xcf};
        for (int j = 0; j < 3; ++j) ram_.write8(stub + 3 + j, i == 8 ? timer[j] : 0xcf);
    }
    ram_.write8(kBios + kStubs + 0x100, 0xcf);
    // For the second interrupt controller
    const uint8_t second[] = {0x0f, 0xff, 0x20, 0xcf};
    for (int i = 0; i < 4; ++i) ram_.write8(kBios + kStubs + 0x140 + i, second[i]);
    for (int i = 0x70; i < 0x78; ++i) ram_.write16(i * 4, kStubs + 0x140);
    // For the mouse: calls the driver with what it has read
    const uint8_t mouse[] = {0x60, 0x1e, 0x06, 0x0f, 0xff, 0x21, 0x09, 0xf6, 0x74, 0x0c, // PUSHA, PUSH DS, PUSH ES, the function, OR SI, SI, JZ
        0x50, 0x53, 0x51, 0x52, 0x2e, 0xff, 0x1e, kMouseCall & 0xff, kMouseCall >> 8, 0x83, 0xc4, 0x08, // PUSH AX, BX, CX, DX, CALL FAR, ADD SP
        0x07, 0x1f, 0x61, 0x0f, 0xff, 0x20, 0xcf};
    static_assert(sizeof(mouse) == 29);
    for (unsigned i = 0; i < sizeof(mouse); ++i) ram_.write8(kBios + kStubs + 0x150 + i, mouse[i]);
    ram_.write16(0x74 * 4, kStubs + 0x150);
    ram_.write32(kBios + kMouseCall, 0);
    // What this PC has, for a function of the BIOS
    const uint8_t configuration[] = {8, 0, 0xfc, 1, 0, 0x60, 0, 0, 0, 0};
    for (unsigned i = 0; i < sizeof(configuration); ++i) ram_.write8(kBios + kConfiguration + i, configuration[i]);
    writeFonts();
    // Restarts, for systems that jump here
    const uint8_t start[] = {0x0f, 0xff, 0x19};
    for (int i = 0; i < 3; ++i) ram_.write8(kBios + 0xfff0 + i, start[i]);
    // Parameters of the disks, at the addresses in 1Eh and 41h
    const uint8_t floppy[] = {0xdf, 2, 0x25, 2, sectorsPerTrack_, 0x1b, 0xff, 0x6c, 0xf6, 15, 8};
    for (unsigned i = 0; i < sizeof(floppy); ++i) ram_.write8(kBios + kStubs + 0x110 + i, floppy[i]);
    ram_.write16(0x1e * 4, kStubs + 0x110);
    ram_.write16(kBios + kStubs + 0x120, cylinders_);
    ram_.write8(kBios + kStubs + 0x122, heads_);
    ram_.write8(kBios + kStubs + 0x12e, sectorsPerTrack_);
    ram_.write16(0x41 * 4, kStubs + 0x120);
    ram_.write8(kBios + 0xfffe, 0xfc); // A PC AT

    const bool isFloppy = drive_ < 0x80;
    // Color screen, 80 columns, and a floppy drive, as MS-DOS 4 does not start without. It is empty
    // if the system is on a hard disk.
    ram_.write16(kData + 0x10, 0x25); // And a mouse
    ram_.write16(kData + 0x13, kMemoryKB);
    ram_.write16(kData + 0x1a, 0x1e);
    ram_.write16(kData + 0x1c, 0x1e);
    ram_.write16(kData + 0x63, 0x3d4);
    ram_.write8(kData + 0x75, isFloppy ? 0 : 1);
    ram_.write16(kData + 0x80, 0x1e);
    ram_.write16(kData + 0x82, 0x3e);
}

bool Machine::boot() {
    problem_ = nullptr;
    restarts_ = false;
    if (!disk_.read(0, sectorBuffer, 1)) { problem_ = "Cannot read the disk"; return false; }
    if (sectorBuffer[510] != 0x55 || sectorBuffer[511] != 0xaa) { problem_ = "A PC cannot start from this disk"; return false; }
    findGeometry();
    writeBios();
    for (uint32_t i = 0; i < 512; ++i) ram_.write8(0x7c00 + i, sectorBuffer[i]);
    pics_[0] = pics_[1] = Pic();
    pics_[0].mask = 0xb8;
    pics_[1].base = 0x70;
    pics_[1].mask = 0xaf;
    ata_ = {};
    ata_.status = kAtaReady;
    ata_.heads = 16;
    ata_.sectors = 63;
    ataLeft_ = 0;
    for (Timer &timer : timers_) timer = Timer();
    fraction_ = 0;
    keyStart_ = keyCount_ = keyCommand_ = keyParameter_ = 0;
    keyMode_ = 0x47;
    keyReady_ = isMouseData_ = mouseReports_ = false;
    mouseCount_ = mouseParameter_ = mouseHave_ = 0;
    setVideoMode(3);
    cpu_.reset();
    cpu_.setA20(false);
    clock_ = 12 * 3600; // Noon, as MS-DOS takes midnight for a missing clock
    cpu_.setFlags(IF);
    cpu_.set(DX, drive_);
    cpu_.set(SP, 0x7c00);
    cpu_.jump(0, 0x7c00);
    updateInterrupts();
    return ram_.healthy();
}

// ---- BIOS ----

// The flags of the caller are on the stack
void Machine::setResult(bool failed) {
    const uint16_t offset = cpu_.get(SP) + 4;
    cpu_.poke(SS, offset, (cpu_.peek(SS, offset) & ~CF) | (failed ? CF : 0));
}
void Machine::setZero(bool zero) {
    const uint16_t offset = cpu_.get(SP) + 4;
    cpu_.poke(SS, offset, (cpu_.peek(SS, offset) & ~ZF) | (zero ? ZF : 0));
}

void Machine::bios(uint8_t number) {
    switch (number) {
        case 0x08: {
            const uint32_t ticks = ram_.read32(kData + 0x6c) + 1;
            ram_.write32(kData + 0x6c, ticks >= 0x1800b0 ? 0 : ticks);
            if (ticks >= 0x1800b0) ram_.write8(kData + 0x70, 1);
            picOut(pics_[0], false, 0x20);
            break;
        }
        case 0x09: biosKeyInterrupt(); break;
        case 0x10: biosVideo(); break;
        case 0x11: cpu_.set(AX, ram_.read16(kData + 0x10)); break;
        case 0x12: cpu_.set(AX, ram_.read16(kData + 0x13)); break;
        case 0x13: biosDisk(); break;
        case 0x14: cpu_.set(AX, 0x8000); break; // No serial port
        case 0x15: biosSystem(); break;
        case 0x20: picOut(pics_[1], false, 0x20); picOut(pics_[0], false, 0x20); break;
        case 0x21: biosMouseInterrupt(); break;
        case 0x16: biosKeyboard(); break;
        case 0x17: cpu_.set(AX, 0x0100 | (cpu_.get(AX) & 0xff)); break; // No printer
        case 0x18: problem_ = "This disk has no system"; break;
        case 0x19: restarts_ = true; break;
        case 0x1a: biosTime(); break;
        case 0x0a: case 0x0b: case 0x0c: case 0x0d: case 0x0e: case 0x0f: picOut(pics_[0], false, 0x20); break;
        default: break;
    }
}

bool Machine::transfer(uint32_t sector, uint32_t count, uint32_t address, bool isWrite) {
    if (sector >= disk_.sectors() || count > disk_.sectors() - sector) return false;
    while (count > 0) {
        const uint32_t part = count < sizeof(sectorBuffer) / 512 ? count : sizeof(sectorBuffer) / 512;
        if (!isWrite && !disk_.read(sector, sectorBuffer, part)) return false;
        for (uint32_t i = 0; i < part * 512;) {
            const uint32_t target = cpu_.a20() ? address + i : (address + i) & ~0x100000u;
            if (target >= RamPager::kSize) return false;
            uint32_t size = RamPager::kPageSize - (target & (RamPager::kPageSize - 1));
            if (size > part * 512 - i) size = part * 512 - i;
            if (isWrite) std::memcpy(sectorBuffer + i, ram_.readable(target), size);
            else if (target < 0xc0000 || target >= 0x100000) std::memcpy(ram_.writable(target), sectorBuffer + i, size);
            i += size;
        }
        if (isWrite && !disk_.write(sector, sectorBuffer, part)) return false;
        sector += part;
        address += part * 512;
        count -= part;
    }
    return true;
}
bool Machine::findSector(uint32_t &sector) const {
    const uint16_t cx = cpu_.get(CX);
    const uint32_t cylinder = cx >> 8 | (cx & 0xc0) << 2, head = cpu_.get(DX) >> 8, number = cx & 0x3f;
    sector = (cylinder * heads_ + head) * sectorsPerTrack_ + number - 1;
    return number > 0 && number <= sectorsPerTrack_ && head < heads_;
}
// A floppy drive for 1.44 MB, without a disk
void Machine::biosEmptyDrive(uint8_t function) {
    if (function == 0x08) {
        cpu_.set(AX, 0);
        cpu_.set(BX, 4);
        cpu_.set(CX, 79 << 8 | 18);
        cpu_.set(DX, 1 << 8 | 1);
        cpu_.set(ES, kBiosSegment);
        cpu_.set(DI, kStubs + 0x110);
    } else if (function == 0x15) cpu_.set(AX, 0x0100);
    else if (function != 0) {
        if (function != 1) diskStatus_ = 0x80; // Not ready
        cpu_.set(AX, diskStatus_ << 8);
        setResult(diskStatus_ != 0);
        return;
    } else cpu_.set(AX, 0);
    setResult(false);
}
void Machine::biosDisk() {
    const uint16_t ax = cpu_.get(AX), dx = cpu_.get(DX);
    const uint8_t function = ax >> 8;
    uint8_t status = 0;
    uint32_t sector;
    if ((dx & 0xff) == 0 && drive_ == 0x80) { biosEmptyDrive(function); return; }
    if ((dx & 0xff) != drive_) {
        // Not there, which has its own answer for the type
        if (function == 0x15) { cpu_.set(AX, 0); setResult(false); return; }
        cpu_.set(AX, 0x0100);
        if (function == 8) { cpu_.set(DX, dx & 0xff00); cpu_.set(CX, 0); }
        setResult(true);
        return;
    }
    switch (function) {
        case 0x00: case 0x04: case 0x0c: case 0x0d: case 0x10: case 0x11: case 0x47: break;
        case 0x01: status = diskStatus_; break;
        case 0x02: case 0x03:
            if (!findSector(sector) || !transfer(sector, ax & 0xff, (cpu_.get(ES) << 4) + cpu_.get(BX), function == 3)) status = 4;
            break;
        case 0x08: {
            const uint16_t last = cylinders_ - 1;
            cpu_.set(CX, (last & 0xff) << 8 | (last >> 2 & 0xc0) | sectorsPerTrack_);
            cpu_.set(DX, (heads_ - 1) << 8 | 1);
            if (drive_ < 0x80) {
                cpu_.set(BX, sectorsPerTrack_ == 36 ? 5 : sectorsPerTrack_ == 18 ? 4 : sectorsPerTrack_ == 15 ? 2 : cylinders_ == 40 ? 1 : 3);
                cpu_.set(ES, kBiosSegment);
                cpu_.set(DI, kStubs + 0x110);
            }
            cpu_.set(AX, 0);
            break;
        }
        case 0x15:
            cpu_.set(AX, drive_ < 0x80 ? 0x0100 : 0x0300);
            if (drive_ >= 0x80) { cpu_.set(CX, disk_.sectors() >> 16); cpu_.set(DX, disk_.sectors()); }
            setResult(false);
            return;
        case 0x41:
            if (drive_ < 0x80 || cpu_.get(BX) != 0x55aa) { status = 1; break; }
            cpu_.set(BX, 0xaa55);
            cpu_.set(CX, 1);
            cpu_.set(AX, 0x0100);
            setResult(false);
            return;
        case 0x42: case 0x43: {
            const uint32_t packet = (cpu_.get(DS) << 4) + cpu_.get(SI);
            const uint32_t address = (ram_.read16(packet + 6) << 4) + ram_.read16(packet + 4);
            if (ram_.read32(packet + 12) != 0 || !transfer(ram_.read32(packet + 8), ram_.read16(packet + 2), address, function == 0x43)) status = 4;
            break;
        }
        case 0x48: {
            const uint32_t target = (cpu_.get(DS) << 4) + cpu_.get(SI);
            const uint32_t values[] = {2u << 16 | 26, cylinders_, heads_, sectorsPerTrack_, disk_.sectors(), 0};
            for (int i = 0; i < 6; ++i) ram_.write32(target + i * 4, values[i]);
            ram_.write16(target + 24, 512);
            break;
        }
        default: status = 1; break;
    }
    if (function != 1) diskStatus_ = status;
    cpu_.set(AX, status << 8 | (status ? 0 : ax & 0xff));
    if (function == 8 && !status) cpu_.set(AX, 0);
    setResult(status != 0);
}

// The keys wait in a ring in the variables of the BIOS
void Machine::pushKey(uint16_t key) {
    const uint16_t end = ram_.read16(kData + 0x1c), next = end + 2 == 0x3e ? 0x1e : end + 2;
    if (next == ram_.read16(kData + 0x1a)) return;
    ram_.write16(kData + end, key);
    ram_.write16(kData + 0x1c, next);
}
void Machine::biosKeyInterrupt() {
    const uint8_t code = in(0x60), key = code & 0x7f;
    uint8_t flags = ram_.read8(kData + 0x17);
    const uint8_t modifier = key == 0x36 ? 1 : key == 0x2a ? 2 : key == 0x1d ? 4 : key == 0x38 ? 8 : 0;
    if (modifier) flags = code & 0x80 ? flags & ~modifier : flags | modifier;
    else if (code == 0x3a) flags ^= 0x40;
    ram_.write8(kData + 0x17, flags);
    if (!modifier && !(code & 0x80) && code != 0x3a) {
        uint8_t character = key > 0 && key < sizeof(kPlain) ? (flags & 3 ? kShifted : kPlain)[key - 1] : 0;
        const bool isLetter = (character | 32) >= 'a' && (character | 32) <= 'z';
        if (isLetter && flags & 0x40) character ^= 32;
        if (key >= 0x3b && key <= 0x58) {
            uint8_t code = key;
            const bool isFunction = key <= 0x44 || key >= 0x57;
            if (key == 0x4a || key == 0x4e) character = key == 0x4a ? '-' : '+';
            if (flags & 8) code = !isFunction ? 0 : key <= 0x44 ? key + 0x2d : key + 0x34;
            else if (flags & 4) code = controlCode(key);
            else if (isFunction && flags & 3) code = key <= 0x44 ? key + 0x19 : key + 0x30;
            else if (key >= 0x57) code = key + 0x2e;
            if (code) pushKey(code << 8 | (flags & 12 ? 0 : character));
        } else if (flags & 8) pushKey((key >= 0x02 && key <= 0x0d ? key + 0x76 : key) << 8);
        else if (flags & 4) {
            // With letters and [ \ ], and a few others
            if (isLetter || (key >= 0x1a && key <= 0x1b) || key == 0x2b) pushKey(key << 8 | (kPlain[key - 1] & 31));
            else if (key == 0x1c) pushKey(key << 8 | '\n');
            else if (key == 0x0e) pushKey(key << 8 | 0x7f);
            else if (key == 0x01 || key == 0x39) pushKey(key << 8 | character);
            else if (key == 0x03) pushKey(0x0300);
            else if (key == 0x07) pushKey(0x071e);
            else if (key == 0x0c) pushKey(0x0c1f);
            else if (key == 0x0f) pushKey(0x9400);
        } else if (key == 0x0f && flags & 3) pushKey(0x0f00);
        else if (character) pushKey(key << 8 | character);
    }
    picOut(pics_[0], false, 0x20);
}
void Machine::biosKeyboard() {
    const uint8_t function = cpu_.get(AX) >> 8 & 0xef;
    const uint16_t start = ram_.read16(kData + 0x1a);
    const bool isEmpty = start == ram_.read16(kData + 0x1c);
    if (function == 0) {
        if (isEmpty) { // Waits
            cpu_.repeatBios();
            cpu_.waitForInterrupt();
            return;
        }
        cpu_.set(AX, ram_.read16(kData + start));
        ram_.write16(kData + 0x1a, start + 2 == 0x3e ? 0x1e : start + 2);
    } else if (function == 1) {
        if (!isEmpty) cpu_.set(AX, ram_.read16(kData + start));
        setZero(isEmpty);
    } else if (function == 2) cpu_.set(AX, (cpu_.get(AX) & 0x1000 ? 0 : cpu_.get(AX) & 0xff00) | ram_.read8(kData + 0x17));
    else if (function == 5) { pushKey(cpu_.get(CX)); cpu_.set(AX, cpu_.get(AX) & 0xff00); }
}
void Machine::biosTime() {
    switch (cpu_.get(AX) >> 8) {
        case 0:
            cpu_.set(DX, ram_.read16(kData + 0x6c));
            cpu_.set(CX, ram_.read16(kData + 0x6e));
            cpu_.set(AX, ram_.read8(kData + 0x70));
            ram_.write8(kData + 0x70, 0);
            break;
        case 1:
            ram_.write16(kData + 0x6c, cpu_.get(DX));
            ram_.write16(kData + 0x6e, cpu_.get(CX));
            break;
        case 2:
            cpu_.set(CX, cmos(4) << 8 | cmos(2));
            cpu_.set(DX, cmos(0) << 8);
            setResult(false);
            break;
        case 4:
            cpu_.set(CX, 0x2000 | cmos(9));
            cpu_.set(DX, cmos(8) << 8 | cmos(7));
            setResult(false);
            break;
        default: setResult(true); break;
    }
}

// Drivers for the mouse use these instead of the ports
bool Machine::biosMouse(uint8_t function) {
    const uint8_t parameter = cpu_.get(BX) >> 8;
    uint8_t status = 0;
    switch (function) {
        case 0:
            if (parameter && !ram_.read32(kBios + kMouseCall)) { status = 5; break; } // Nobody would get it
            mouseReports_ = parameter;
            mouseX_ = mouseY_ = 0;
            mouseHave_ = 0;
            break;
        case 1: mouseReports_ = false; cpu_.set(BX, 0x00aa); break;
        case 5: mouseReports_ = false; if (parameter != 3) status = 2; break;
        case 2: case 3: break; // How often, and how precise
        case 4: cpu_.set(BX, cpu_.get(BX) & 0xff); break;
        case 6:
            if (parameter == 0) { cpu_.set(BX, mouseReports_ ? 0x20 : 0); cpu_.set(CX, 2); cpu_.set(DX, 100); }
            else if (parameter > 2) status = 1;
            break;
        case 7:
            ram_.write16(kBios + kMouseCall, cpu_.get(BX));
            ram_.write16(kBios + kMouseCall + 2, cpu_.get(ES));
            break;
        default: status = 1; break;
    }
    cpu_.set(AX, status << 8);
    return status != 0;
}
// Collects three bytes. SI says whether to call the driver.
void Machine::biosMouseInterrupt() {
    cpu_.set(SI, 0);
    if (!keyReady_ || !isMouseData_) return;
    const uint8_t value = in(0x60);
    if (mouseHave_ == 0 && !(value & 8)) return; // Not the start
    mousePacket_[mouseHave_++] = value;
    if (mouseHave_ < 3) return;
    mouseHave_ = 0;
    if (!mouseReports_ || !ram_.read32(kBios + kMouseCall)) return;
    cpu_.set(AX, mousePacket_[0]);
    cpu_.set(BX, mousePacket_[1]);
    cpu_.set(CX, mousePacket_[2]);
    cpu_.set(DX, 0);
    cpu_.set(SI, 1);
}

// Copies between the memory above and below 1 MB, with two descriptors that say where
void Machine::copyExtended() {
    uint32_t bases[2];
    for (int i = 0; i < 2; ++i) {
        const uint16_t entry = cpu_.get(SI) + 0x10 + i * 8;
        bases[i] = cpu_.peek(ES, entry + 2) | cpu_.peek(ES, entry + 3) << 8 | cpu_.peek(ES, entry + 4) << 16 | static_cast<uint32_t>(cpu_.peek(ES, entry + 7)) << 24;
    }
    const uint32_t size = cpu_.get(CX) * 2u;
    for (uint32_t i = 0; i < size; i += 2) ram_.write16(bases[1] + i, ram_.read16(bases[0] + i));
}
void Machine::biosSystem() {
    const uint16_t ax = cpu_.get(AX);
    bool failed = false;
    if (ax >> 8 == 0x88) cpu_.set(AX, kExtendedKB);
    else if (ax == 0xe801) {
        cpu_.set(AX, kExtendedKB); cpu_.set(CX, kExtendedKB);
        cpu_.set(BX, 0); cpu_.set(DX, 0);
    } else if (ax == 0xe820 && cpu_.get32(DX) == 0x534d4150 && cpu_.get32(BX) < 3) {
        static constexpr uint32_t kAreas[3][3] = {{0, kMemoryKB * 1024u, 1}, {0xf0000, 0x10000, 2}, {0x100000, kExtendedKB * 1024u, 1}};
        const uint32_t index = cpu_.get32(BX);
        const uint32_t values[] = {kAreas[index][0], 0, kAreas[index][1], 0, kAreas[index][2]};
        for (int i = 0; i < 20; ++i) cpu_.poke(ES, static_cast<uint16_t>(cpu_.get(DI) + i), values[i / 4] >> (i & 3) * 8);
        cpu_.set32(AX, 0x534d4150);
        cpu_.set32(CX, 20);
        cpu_.set32(BX, index < 2 ? index + 1 : 0);
    } else if (ax >> 8 == 0x87) { copyExtended(); cpu_.set(AX, 0); setZero(true); }
    else if (ax == 0x2400 || ax == 0x2401) { cpu_.setA20(ax & 1); cpu_.set(AX, 0); }
    else if (ax == 0x2402) cpu_.set(AX, cpu_.a20());
    else if (ax == 0x2403) { cpu_.set(AX, 0); cpu_.set(BX, 3); }
    else if (ax >> 8 == 0xc0) {
        cpu_.set(ES, kBiosSegment);
        cpu_.set(BX, kConfiguration);
        cpu_.set(AX, ax & 0xff);
    } else if (ax >> 8 == 0xc2) failed = biosMouse(ax);
    else if (ax >> 8 == 0x86) {} // Waits, which nothing here needs
    else { cpu_.set(AX, 0x8600 | (ax & 0xff)); failed = true; }
    setResult(failed);
}
}
