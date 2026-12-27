#pragma once
#include <stdint.h>
#include "cpu.h"

namespace x86 {
// A VGA card. In the modes with 16 colors, four planes share each address: their bytes are next
// to each other in the memory here, so that one access to the RAM reaches all of them. Text and
// the modes of the CGA card stay in the usual memory at B8000h.
class Vga {
public:
    static constexpr int kColumns = 80, kRows = 25;
    struct Cursor { uint8_t column, row; bool visible; };

    Vga(RamPager &ram, Cpu &cpu) : ram_(ram), cpu_(cpu) {}
    // One of the modes of the BIOS. Returns false if it does not exist.
    bool setMode(uint8_t mode, bool clear);
    static bool hasMode(uint8_t mode);
    void save();
    void restore();

    static bool hasPort(uint16_t port) { return port >= 0x3c0 && port <= 0x3da && port != 0x3d0; }
    uint8_t in(uint16_t port);
    void out(uint16_t port, uint8_t value);

    // For the CPU, see Bus
    uint8_t *map(uint32_t address, bool isWrite);
    uint32_t load(uint32_t address, uint32_t size);
    void save(uint32_t address, uint32_t size, uint32_t value);

    // Text
    bool isText() const { return !(graphics_[6] & 1); }
    void readRow(int row, uint16_t *cells);
    Cursor cursor() const;
    uint16_t start() const { return crtc_[12] << 8 | crtc_[13]; }
    void setStart(uint16_t start);
    void setCursor(uint16_t position) { crtc_[14] = position >> 8; crtc_[15] = position; }
    void setCursorLines(uint16_t lines) { crtc_[10] = lines >> 8; crtc_[11] = lines; }

    // Pictures
    int width() const;
    int height() const;
    // Starts another look at the memory. Returns whether something has changed since the last one.
    bool beginFrame();
    bool isLineChanged(int line) const;
    void redraw() { isStale_ = true; }
    bool isRedrawn() const { return isRedrawn_; } // Everything, since beginFrame
    // Where the CPU wrote last, in a mode with planes. Returns false if there was nothing since the last call.
    bool lastChange(int &x, int &y);
    // For reading a line: 8 pixels at a time, as colors for the display
    void selectLine(int line) { lineAddress_ = findLine(line); }
    uint32_t lineAddress(int line) const { return findLine(line); }
    void selectAddress(uint32_t address) { lineAddress_ = address; }
    void readColors(int cell, uint16_t *colors);

    // For the BIOS
    uint8_t pixel(int x, int y);
    void setPixel(int x, int y, uint8_t color, bool isXor);
    void clear();
    // Moves lines of pixels, for whole cells of 8 pixels
    void copyLine(int to, int from, int cell, int cells);
    void fillLine(int line, int cell, int cells, uint8_t color);
    uint8_t attribute(uint8_t index) const { return attributes_[index]; }
    void setAttribute(uint8_t index, uint8_t value);
    void readPalette(uint8_t index, uint8_t *color) const;
    void setPalette(uint8_t index, const uint8_t *color);
    bool has256Colors() const { return graphics_[5] & 0x40; }
    bool isCga() const { return !isText() && (graphics_[6] & 12) == 12; }
private:
    static constexpr uint32_t kNoOffset = ~0u;
    static constexpr int kMarks = 9; // One bit for each page: 256 of the card, and 32 at B8000h
    struct Registers;
    RamPager &ram_;
    Cpu &cpu_;
    uint8_t sequencer_[5]{}, crtc_[25]{}, graphics_[9]{}, attributes_[21]{};
    uint8_t misc_ = 0, sequencerIndex_ = 0, crtcIndex_ = 0, graphicsIndex_ = 0, attributeIndex_ = 0;
    bool attributeData_ = false; // What the next byte for the attributes is
    uint8_t paletteMask_ = 0xff, paletteRead_ = 0, paletteWrite_ = 0, paletteStep_ = 0, statusReads_ = 0;
    bool paletteReads_ = false;
    bool isStale_ = true, isRedrawn_ = false; // The whole picture
    uint32_t lastOffset_ = kNoOffset;
    uint32_t latch_ = 0;
    uint32_t marks_[kMarks]{}, changed_[kMarks]{};
    uint8_t palette_[256][3]{};
    uint16_t colors_[16]{};
    uint32_t lineAddress_ = 0; // Of the selected line

    bool isLinear() const { return sequencer_[4] & 8; }
    // Whether a byte of the CPU is a byte in the memory
    bool isPlain() const;
    void mark(uint32_t page) { marks_[page >> 5] |= 1u << (page & 31); }
    uint32_t *planes(uint32_t offset, bool isWrite); // Of 8 pixels
    uint8_t loadByte(uint32_t address);
    void saveByte(uint32_t address, uint8_t value);
    uint32_t findLine(int line) const;
    uint32_t pitch() const { return crtc_[19] * 2u; }
    uint16_t color(uint8_t index) const;
    void updateColors();
    void setRegister(uint8_t *registers, uint8_t index, uint8_t value);
};
}
