#include "display.h"

namespace x86 {
namespace {
// As in color.h of the firmware: red is in the lowest bits
constexpr uint16_t pack(uint32_t red, uint32_t green, uint32_t blue) { return red >> 3 | (green >> 2) << 5 | (blue >> 3) << 11; }
}

// ---- Text ----

int Display::rows() const {
    const int height = (card_->cr[9] & 31) + 1, count = lines() / height;
    return count < 1 ? 1 : count > kMaxRows ? kMaxRows : count;
}
void Display::readRow(int row, uint16_t *cells) {
    const int columns = card_->cr[1] + 1;
    const uint32_t first = start() * 4 + row * pitch();
    for (int i = 0; i < kColumns; ++i) {
        if (i >= columns) { cells[i] = 0x0720; continue; }
        const uint8_t *cell = guest_read(VGA_RAM_BASE + ((first + i * 4) & 0x3ffff));
        cells[i] = cell[0] | cell[1] << 8;
    }
}
Display::Cursor Display::cursor() const {
    const int position = (card_->cr[14] << 8 | card_->cr[15]) - start(), pitch = this->pitch() / 4;
    const int row = pitch && position >= 0 ? position / pitch : kMaxRows, column = pitch ? position % pitch : 0;
    if (row >= rows() || column >= kColumns || (card_->cr[10] & 0x20) || (card_->cr[10] & 31) > (card_->cr[11] & 31)) return {0, 0, false};
    return {static_cast<uint8_t>(column), static_cast<uint8_t>(row), true};
}

// ---- Pictures ----

int Display::bits() const {
    if (!(card_->gr[5] & 0x40)) return card_->gr[5] & 0x20 ? 2 : 4;
    return isVbe() ? card_->vbe_regs[VBE_DISPI_INDEX_BPP] : 8;
}
int Display::repeat() const {
    return card_->cr[9] & 0x80 ? 2 : (card_->cr[9] & 31) + 1;
}
int Display::width() const { return (card_->cr[1] + 1) * (bits() == 8 && !isVbe() ? 4 : 8); }
int Display::height() const { return lines() / repeat(); }

uint32_t Display::lineAddress(int line) const {
    if (isVbe()) return card_->vbe_start_addr * 4 + line * pitch();
    uint32_t start = this->start();
    if (isCga()) {
        const uint32_t half = card_->cr[23] & 0x40 ? 0x8000 : 0x4000;
        return ((start * 4 + (line >> 1) * pitch()) & 0x3ffff & ~half) | (line & 1 ? half : 0);
    }
    // The lower part of the screen can start at 0
    const int split = card_->cr[24] | (card_->cr[7] & 0x10) << 4 | (card_->cr[9] & 0x40) << 3;
    if (line * repeat() > split) { line -= split / repeat() + 1; start = 0; }
    return (start * 4 + line * pitch()) & 0x3ffff;
}
bool Display::beginFrame() {
    bool isChanged = card_->redraw;
    isRedrawn_ = isChanged;
    card_->redraw = 0;
    for (uint32_t i = 0; i < kWords; ++i) {
        changed_[i] = isRedrawn_ ? ~0u : card_->dirty[i];
        if (card_->dirty[i]) isChanged = true;
        card_->dirty[i] = 0;
    }
    if (isRedrawn_) for (int i = 0; i < 16; ++i) {
        uint8_t index = card_->ar[i & card_->ar[18]] & 63;
        if (card_->ar[16] & 0x80) index = (index & 15) | (card_->ar[20] & 3) << 4;
        colors_[i] = color(index | (card_->ar[20] & 12) << 4);
    }
    return isChanged;
}
bool Display::isLineChanged(int line) const {
    const uint32_t first = lineAddress(line), size = pitch();
    for (uint32_t page = first >> 10; page <= (first + (size ? size - 1 : 0)) >> 10; ++page)
        if (page < VGA_RAM_SIZE >> 10 && changed_[page >> 5] >> (page & 31) & 1) return true;
    return false;
}
bool Display::lastChange(int &x, int &y) {
    const uint32_t write = card_->last_write, first = isVbe() ? card_->vbe_start_addr * 4 : start() * 4, offset = write - first;
    card_->last_write = kNoWrite;
    if (write == kNoWrite || write < first || isText() || isCga() || pitch() == 0 || offset / pitch() >= static_cast<uint32_t>(height())) return false;
    const int size = bits();
    x = size == 4 ? offset % pitch() / 4 * 8 : offset % pitch() / ((size + 7) / 8);
    y = offset / pitch();
    return x < width();
}
uint16_t Display::color(uint8_t index) const {
    const uint8_t *color = card_->palette + (index & card_->dac_mask) * 3;
    const int shift = card_->dac_8bit ? 0 : 2;
    return pack((color[0] << shift) & 0xff, (color[1] << shift) & 0xff, (color[2] << shift) & 0xff);
}
void Display::readColors(int cell, uint16_t *colors) {
    const int size = bits();
    const uint32_t limit = isVbe() ? VGA_RAM_SIZE : 0x40000;
    if (size == 4 || size == 2) {
        const uint32_t address = VGA_RAM_BASE + ((lineAddress_ + cell * 4) & ~3u) % limit;
        if (size == 2) {
            // Two bytes, in the first two planes
            const uint8_t *data = guest_read(address);
            const uint32_t pair = data[0] << 8 | data[1];
            for (int i = 0; i < 8; ++i) colors[i] = colors_[pair >> (14 - i * 2) & 3];
            return;
        }
        const uint32_t planes = *reinterpret_cast<const uint32_t *>(guest_read(address));
        for (int i = 0; i < 8; ++i) {
            const uint32_t pixel = planes >> (7 - i);
            colors[i] = colors_[(pixel & 1) | (pixel >> 7 & 2) | (pixel >> 14 & 4) | (pixel >> 21 & 8)];
        }
        return;
    }
    const int bytes = (size + 7) / 8;
    for (int i = 0; i < 8; ++i) {
        const uint32_t address = lineAddress_ + (cell * 8 + i) * bytes;
        if (address + bytes > limit) { colors[i] = 0; continue; }
        if (bytes == 1) { colors[i] = color(*guest_read(VGA_RAM_BASE + address)); continue; }
        uint32_t value = 0;
        // With 3 bytes, a pixel can be in two pages
        for (int j = 0; j < bytes && j < 3; ++j) value |= *guest_read(VGA_RAM_BASE + address + j) << j * 8;
        if (bytes > 2) colors[i] = pack(value >> 16 & 0xff, value >> 8 & 0xff, value & 0xff);
        else colors[i] = size == 15 ? value >> 10 | (value & 0x3e0) << 1 | (value & 31) << 11 : value >> 11 | (value & 0x7e0) | (value & 31) << 11;
    }
}
}
