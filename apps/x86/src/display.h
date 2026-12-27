#pragma once
#include <stdint.h>
extern "C" {
#include "tiny386/vga_state.h"
}

namespace x86 {
// What is visible on the screen of the PC: finds the text, or the colors of the pixels, in the
// memory of its graphics card. Its memory has groups of 4 bytes, with one from each plane.
class Display {
public:
    static constexpr int kColumns = 80, kMaxRows = 60;
    struct Cursor { uint8_t column, row; bool visible; };
    // Has to be set before anything else is used
    void attach(VGAState *card) { card_ = card; redraw(); }

    // Text
    bool isText() const { return !(card_->gr[6] & 1); }
    int rows() const; // Up to kMaxRows
    void readRow(int row, uint16_t *cells);
    Cursor cursor() const;

    // Pictures
    int width() const;
    int height() const;
    // Starts another look at the memory. Returns whether something has changed since the last one.
    bool beginFrame();
    bool isLineChanged(int line) const;
    void redraw() { card_->redraw = 1; }
    bool isRedrawn() const { return isRedrawn_; } // Everything, since beginFrame
    // Where the PC wrote last. Returns false if there was nothing since the last call.
    bool lastChange(int &x, int &y);
    // For reading a line: 8 pixels at a time, as colors for the display
    void selectLine(int line) { lineAddress_ = lineAddress(line); }
    uint32_t lineAddress(int line) const;
    void selectAddress(uint32_t address) { lineAddress_ = address; }
    void readColors(int cell, uint16_t *colors);
private:
    static constexpr uint32_t kNoWrite = ~0u, kWords = VGA_RAM_SIZE / 1024 / 32;
    VGAState *card_ = nullptr;
    bool isRedrawn_ = false;
    uint32_t changed_[kWords]{};
    uint32_t lineAddress_ = 0;
    uint16_t colors_[16]{};

    bool isVbe() const { return card_->vbe_regs[VBE_DISPI_INDEX_ENABLE] & VBE_DISPI_ENABLED; }
    // Of one pixel, 4 for all modes with planes
    int bits() const;
    uint32_t start() const { return card_->cr[12] << 8 | card_->cr[13]; }
    uint32_t pitch() const { return isVbe() ? card_->vbe_line_offset : card_->cr[19] * 8u; }
    int lines() const { return (card_->cr[18] | (card_->cr[7] & 2) << 7 | (card_->cr[7] & 0x40) << 3) + 1; }
    int repeat() const;
    bool isCga() const { return !(card_->cr[23] & 1); } // Every second line is in the other half
    uint16_t color(uint8_t index) const;
};
}
