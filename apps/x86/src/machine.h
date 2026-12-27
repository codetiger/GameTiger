#pragma once
#include <stdint.h>
#include "vga.h"

namespace x86 {
// The hard disk or floppy disk that the machine starts from
class Disk {
public:
    virtual ~Disk() = default;
    virtual uint32_t sectors() const = 0;
    virtual bool read(uint32_t sector, uint8_t *data, uint32_t count) = 0;
    virtual bool write(uint32_t sector, const uint8_t *data, uint32_t count) = 0;
};

constexpr uint32_t kBios = 0xf0000, kStubs = 0xe000; // Where the code of the BIOS is
constexpr uint32_t kData = 0x400; // The variables of the BIOS
constexpr uint16_t kMouseCall = 0xe180, kConfiguration = 0xe190; // In its segment

// A PC AT with a VGA card, a keyboard, a mouse and one disk
class Machine : private Bus {
public:
    Machine(RamPager &ram, Disk &disk) : ram_(ram), disk_(disk), cpu_(ram, *this), vga_(ram, cpu_) {}
    // Loads the first sector of the disk. Returns false if that is not possible.
    bool boot();
    // Runs for a moment. The time is how long it was since the last call.
    void run(int instructions, uint32_t microseconds);
    // Whether it only waits for the next interrupt
    bool idle() const { return cpu_.halted(); }
    // Why it does not go on, or NULL
    const char *problem() const { return problem_; }

    // A code of an XT keyboard. The highest bit says that the key was released.
    void key(uint8_t scanCode);
    bool keyboardFull() const { return keyCount_ > kKeys - 4; }

    // How far it was moved to the right and down. Bit 0 is the left button, and bit 1 the right one.
    void mouse(int x, int y, uint8_t buttons);
    // Whether a program uses it
    bool usesMouse() const { return mouseReports_; }

    Vga &vga() { return vga_; }

    // To go on later, together with the RAM
    struct State;
    // Such a transfer of the disk would get lost in a saved state
    bool transferring() const { return ataLeft_ != 0; }
    static uint32_t stateSize();
    void save(void *state);
    void restore(const void *state);

    Cpu &cpu() { return cpu_; }
private:
    static constexpr int kKeys = 32;
    struct Pic { uint8_t mask = 0xff, request = 0, service = 0, base = 8, step = 0; bool readsService = false, needsLast = false; };
    struct Timer { uint32_t reload = 0x10000, position = 0; uint16_t latch = 0; uint8_t access = 3, mode = 3; bool isLatched = false, high = false, writesHigh = false; uint8_t low = 0; };

    RamPager &ram_;
    Disk &disk_;
    Cpu cpu_;
    Vga vga_;
    const char *problem_ = nullptr;
    Pic pics_[2];
    Timer timers_[3];
    uint32_t fraction_ = 0; // Of the time, in units of the timer
    uint8_t keys_[kKeys]{};
    uint8_t keyStart_ = 0, keyCount_ = 0, keyData_ = 0;
    bool keyReady_ = false;
    uint8_t keyCommand_ = 0, keyMode_ = 0x45, keyParameter_ = 0, port61_ = 0, cmosIndex_ = 0, statusReads_ = 0;
    bool isMouseData_ = false, mouseReports_ = false; // What is ready to be read, and whether it sends its movement
    int mouseX_ = 0, mouseY_ = 0; // Not sent yet
    uint8_t mouseButtons_ = 0, mouseSentButtons_ = 0, mouseParameter_ = 0, mouseCount_ = 0, mouseData_[8]{};
    uint8_t mouseHave_ = 0, mousePacket_[3]{}; // For the BIOS
    uint32_t clock_ = 0, clockFraction_ = 0; // Seconds since the start of 2026, and microseconds
    bool restarts_ = false;
    // The registers of the disk controller
    struct Ata { uint8_t features, count, sector, low, high, select, status, error, control, heads, sectors, isWrite; } ata_{};
    uint32_t ataSector_ = 0, ataLeft_ = 0; // Still to transfer
    uint16_t ataPosition_ = 0, ataEnd_ = 0; // In the buffer
    uint8_t drive_ = 0x80, heads_ = 16, sectorsPerTrack_ = 63, diskStatus_ = 0;
    uint16_t cylinders_ = 0;

    uint8_t in(uint16_t port) override;
    void out(uint16_t port, uint8_t value) override;
    uint16_t in16(uint16_t port) override;
    void out16(uint16_t port, uint16_t value) override;
    uint8_t acknowledge() override;
    uint8_t *map(uint32_t address, bool isWrite) override { return vga_.map(address, isWrite); }
    uint32_t load(uint32_t address, uint32_t size) override { return address - 0xa0000 < 0x20000 ? vga_.load(address, size) : ~0u; }
    void save(uint32_t address, uint32_t size, uint32_t value) override { if (address - 0xa0000 < 0x20000) vga_.save(address, size, value); }
    void bios(uint8_t number) override;

    void request(uint8_t line);
    void updateInterrupts();
    int pending(const Pic &pic) const;
    void picOut(Pic &pic, bool isData, uint8_t value);
    void advance(uint32_t microseconds);
    void nextKey();
    void nextMouse();
    void answerMouse(uint8_t value);
    void mouseOut(uint8_t value);
    void answerKey(uint8_t value);
    void keyboardOut(uint8_t value);
    uint8_t cmos(uint8_t index) const;

    bool hasAta() const { return drive_ >= 0x80; }
    uint8_t ataIn(uint8_t index);
    void ataOut(uint8_t index, uint8_t value);
    void ataCommand(uint8_t command);
    void ataIdentify();
    void ataFill();
    void ataFinishSector();
    void ataDone(uint8_t error);
    void ataInterrupt() { if (!(ata_.control & 2)) request(14); }

    void findGeometry();
    bool findPartitionGeometry();
    void setGeometry(uint32_t heads, uint32_t sectorsPerTrack);
    void writeBios();
    void setResult(bool failed); // The carry flag of the caller
    void setZero(bool zero);
    bool biosMouse(uint8_t function);
    void biosMouseInterrupt();

    // In videobios.cpp
    void writeFonts();
    void setVideoMode(uint8_t mode);
    void biosVideo();
    void biosPalette();
    void drawCharacter(int column, int row, uint8_t character, uint8_t color);
    uint8_t readCharacter(int column, int row);
    int videoColumns() { return ram_.read16(kData + 0x4a); }
    int videoRows() { return ram_.read8(kData + 0x84) + 1; }
    int characterHeight() { return ram_.read16(kData + 0x85); }
    void biosDisk();
    void biosEmptyDrive(uint8_t function);
    void biosKeyboard();
    void biosKeyInterrupt();
    void biosTime();
    void biosSystem();
    void copyExtended();
    void typeCharacter(uint8_t character);
    void scroll(int top, int left, int bottom, int right, int lines, uint8_t attribute, bool down);
    void setBiosCursor(uint8_t row, uint8_t column);
    void pushKey(uint16_t key);
    bool transfer(uint32_t sector, uint32_t count, uint32_t address, bool isWrite);
    bool findSector(uint32_t &sector) const;
};
}
