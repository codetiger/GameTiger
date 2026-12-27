// The functions of the BIOS for the screen. In the modes with graphics, it draws the letters.
#include <cstring>
#include "machine.h"

namespace x86 {
namespace {
struct Glyph { uint16_t offset; uint8_t width, height; int8_t x, y; uint8_t advance; };
struct Font { uint8_t height; const Glyph *glyphs; const uint8_t *pixels; };
#include "generated/fonts.h"

constexpr uint32_t kTextMemory = 0xb8000;
// The letters in the ROM, with 8 lines (in two parts, as programs expect the first one here), 14 and 16
constexpr uint16_t kFont8 = 0xfa6e, kFont8Upper = 0xa000, kFont14 = 0x8000, kFont16 = 0x9000;

// Where the lines go in the characters from B0h to DFh: 1 up, 2 down, 4 left, 8 right
constexpr uint8_t kLines[48] = {0, 0, 0, 3, 7, 7, 7, 6, 6, 7, 3, 6, 5, 5, 5, 6, 9, 13, 14, 11, 12, 15, 11, 11,
    9, 10, 13, 14, 11, 12, 15, 13, 13, 14, 14, 9, 9, 10, 10, 15, 15, 5, 10, 0, 0, 0, 0, 0};

uint8_t fontRow(uint8_t character, int y, int height) {
    if (character >= 0xb0 && character < 0xe0) {
        const uint8_t lines = kLines[character - 0xb0];
        const int middle = height / 2;
        switch (character) {
            case 0xb0: return y & 1 ? 0x22 : 0x88;
            case 0xb1: return y & 1 ? 0x55 : 0xaa;
            case 0xb2: return y & 1 ? 0xdd : 0x77;
            case 0xdb: return 0xff;
            case 0xdc: return y >= middle ? 0xff : 0;
            case 0xdd: return 0xf0;
            case 0xde: return 0x0f;
            case 0xdf: return y < middle ? 0xff : 0;
            default: return (y == middle ? (lines & 4 ? 0xf0 : 0) | (lines & 8 ? 0x1f : 0) : 0) | (lines & (y <= middle ? 1 : 2) || (y == middle && lines & 3) ? 0x18 : 0);
        }
    }
    if (character <= 32 || character > 126) return 0;
    const Glyph &glyph = pixelFont.glyphs[character - 32];
    const int row = y * 8 / height - glyph.y;
    if (row < 0 || row >= glyph.height) return 0;
    uint8_t bits = 0;
    for (int x = 0; x < glyph.width; ++x) {
        const int index = row * glyph.width + x, to = x + glyph.x;
        if (to >= 0 && to < 8 && (pixelFont.pixels[glyph.offset + (index >> 1)] >> ((index & 1) * 4) & 15) > 7) bits |= 0x80 >> to;
    }
    return bits;
}
}

void Machine::writeFonts() {
    for (int i = 0; i < 256; ++i) {
        const uint32_t small = i < 128 ? kFont8 + i * 8 : kFont8Upper + (i - 128) * 8;
        for (int y = 0; y < 8; ++y) ram_.write8(kBios + small + y, fontRow(i, y, 8));
        for (int y = 0; y < 14; ++y) ram_.write8(kBios + kFont14 + i * 14 + y, fontRow(i, y, 14));
        for (int y = 0; y < 16; ++y) ram_.write8(kBios + kFont16 + i * 16 + y, fontRow(i, y, 16));
    }
    ram_.write16(0x1f * 4, kFont8Upper);
}

void Machine::setVideoMode(uint8_t mode) {
    const bool isCleared = !(mode & 0x80);
    mode &= 0x7f;
    if (mode == 7) mode = 3;
    if (!vga_.setMode(mode, isCleared)) return;
    const bool isText = vga_.isText();
    const uint8_t height = isText || vga_.height() > 350 ? 16 : vga_.height() == 350 ? 14 : 8;
    ram_.write8(kData + 0x49, isText ? 3 : mode);
    ram_.write16(kData + 0x4a, isText ? Vga::kColumns : vga_.width() / 8);
    ram_.write16(kData + 0x4c, isText ? 0x1000 : mode == 0x0d ? 0x2000 : mode < 7 || mode == 0x0e ? 0x4000 : mode == 0x10 ? 0x8000 : mode == 0x13 ? 0xfa00 : 0xa000);
    ram_.write16(kData + 0x4e, 0);
    for (int i = 0; i < 8; ++i) ram_.write16(kData + 0x50 + i * 2, 0);
    ram_.write16(kData + 0x60, 0x0607);
    ram_.write8(kData + 0x62, 0);
    ram_.write16(kData + 0x63, 0x3d4);
    ram_.write8(kData + 0x84, (isText ? Vga::kRows : vga_.height() / height) - 1);
    ram_.write16(kData + 0x85, height);
    ram_.write8(kData + 0x87, 0x60); // 256 KB
    ram_.write8(kData + 0x88, 0xf9);
    ram_.write8(kData + 0x89, 0x51);
    ram_.write8(kData + 0x8a, 8);
    ram_.write16(0x43 * 4, height == 16 ? kFont16 : height == 14 ? kFont14 : kFont8);
    ram_.write16(0x43 * 4 + 2, kBiosSegment);
    if (isText) {
        if (isCleared) for (int i = 0; i < 0x4000; ++i) ram_.write16(kTextMemory + i * 2, 7 << 8 | ' ');
        setBiosCursor(0, 0);
    }
}
void Machine::setBiosCursor(uint8_t row, uint8_t column) {
    ram_.write16(kData + 0x50, row << 8 | column);
    if (vga_.isText()) vga_.setCursor(row * Vga::kColumns + column + vga_.start());
}

// The color has the background in the high half for text. With graphics, its highest bit
// combines the letter with what is there.
void Machine::drawCharacter(int column, int row, uint8_t character, uint8_t color) {
    if (column >= videoColumns() || row >= videoRows()) return;
    if (vga_.isText()) { ram_.write16(kTextMemory + (vga_.start() + row * Vga::kColumns + column) * 2, color << 8 | character); return; }
    const int height = characterHeight();
    const bool isSplit = height == 8 && character >= 128;
    const uint32_t vector = ram_.read32((isSplit ? 0x1f : 0x43) * 4), font = (vector >> 16 << 4) + (vector & 0xffff) + (isSplit ? character - 128 : character) * height;
    const bool isXor = color & 0x80 && !vga_.has256Colors();
    for (int y = 0; y < height; ++y) {
        const uint8_t bits = ram_.read8(font + y);
        for (int x = 0; x < 8; ++x)
            if (bits & 0x80 >> x) vga_.setPixel(column * 8 + x, row * height + y, isXor ? color & 0x7f : color, isXor);
            else if (!isXor) vga_.setPixel(column * 8 + x, row * height + y, 0, false);
    }
}
// Compares the pixels with all letters
uint8_t Machine::readCharacter(int column, int row) {
    const int height = characterHeight();
    uint8_t pixels[16]{};
    for (int y = 0; y < height && y < 16; ++y) for (int x = 0; x < 8; ++x) if (vga_.pixel(column * 8 + x, row * height + y)) pixels[y] |= 0x80 >> x;
    const uint32_t vector = ram_.read32(0x43 * 4), font = (vector >> 16 << 4) + (vector & 0xffff);
    for (int i = 0; i < (height == 8 ? 128 : 256); ++i) {
        int y = 0;
        while (y < height && ram_.read8(font + i * height + y) == pixels[y]) ++y;
        if (y == height) return i ? i : ' ';
    }
    return 0;
}

void Machine::scroll(int top, int left, int bottom, int right, int lines, uint8_t attribute, bool down) {
    if (bottom >= videoRows()) bottom = videoRows() - 1;
    if (right >= videoColumns()) right = videoColumns() - 1;
    const int height = bottom - top + 1;
    if (lines == 0 || lines > height) lines = height;
    if (!vga_.isText()) {
        const int size = characterHeight(), count = height * size, start = top * size;
        for (int i = 0; i < count; ++i) {
            const int line = down ? start + count - 1 - i : start + i;
            if (i < count - lines * size) vga_.copyLine(line, down ? line - lines * size : line + lines * size, left, right - left + 1);
            else vga_.fillLine(line, left, right - left + 1, attribute);
        }
        return;
    }
    const uint32_t start = kTextMemory + vga_.start() * 2;
    for (int i = 0; i < height; ++i) {
        const int row = down ? bottom - i : top + i, from = down ? row - lines : row + lines;
        for (int column = left; column <= right; ++column)
            ram_.write16(start + (row * Vga::kColumns + column) * 2,
                i < height - lines ? ram_.read16(start + (from * Vga::kColumns + column) * 2) : attribute << 8 | ' ');
    }
}
void Machine::typeCharacter(uint8_t character) {
    int column = ram_.read8(kData + 0x50), row = ram_.read8(kData + 0x51);
    if (character == 7) return;
    if (character == 8) { if (column > 0) --column; }
    else if (character == '\r') column = 0;
    else if (character == '\n') ++row;
    else {
        if (vga_.isText()) ram_.write8(kTextMemory + (vga_.start() + row * Vga::kColumns + column) * 2, character);
        else drawCharacter(column, row, character, cpu_.get(BX) >> 8 == 0 && (cpu_.get(BX) & 0xff) ? cpu_.get(BX) & 0xff : 7);
        if (++column >= videoColumns()) { column = 0; ++row; }
    }
    if (row >= videoRows()) { scroll(0, 0, videoRows() - 1, videoColumns() - 1, 1, vga_.isText() ? 7 : 0, false); row = videoRows() - 1; }
    setBiosCursor(row, column);
}

void Machine::biosPalette() {
    const uint16_t ax = cpu_.get(AX), bx = cpu_.get(BX), cx = cpu_.get(CX), dx = cpu_.get(DX);
    uint8_t color[3];
    switch (ax & 0xff) {
        case 0x00: vga_.setAttribute(bx & 0xff, bx >> 8); break;
        case 0x01: vga_.setAttribute(17, bx >> 8); break;
        case 0x02: for (int i = 0; i < 17; ++i) vga_.setAttribute(i, cpu_.peek(ES, static_cast<uint16_t>(dx + i))); break;
        case 0x03: vga_.setAttribute(16, (vga_.attribute(16) & ~8) | (bx & 1) << 3); break;
        case 0x07: cpu_.set(BX, (bx & 0xff) | vga_.attribute(bx & 31) << 8); break;
        case 0x08: cpu_.set(BX, (bx & 0xff) | vga_.attribute(17) << 8); break;
        case 0x09: for (int i = 0; i < 17; ++i) cpu_.poke(ES, static_cast<uint16_t>(dx + i), vga_.attribute(i)); break;
        case 0x10: color[0] = dx >> 8; color[1] = cx >> 8; color[2] = cx; vga_.setPalette(bx, color); break;
        case 0x12:
            for (int i = 0; i < cx && i < 256; ++i) {
                for (int j = 0; j < 3; ++j) color[j] = cpu_.peek(ES, static_cast<uint16_t>(dx + i * 3 + j));
                vga_.setPalette(bx + i, color);
            }
            break;
        case 0x13:
            if (bx & 0xff) vga_.setAttribute(20, bx >> 8);
            else vga_.setAttribute(16, (vga_.attribute(16) & 0x7f) | (bx >> 8 & 1) << 7);
            break;
        case 0x15: vga_.readPalette(bx, color); cpu_.set(DX, color[0] << 8 | (dx & 0xff)); cpu_.set(CX, color[1] << 8 | color[2]); break;
        case 0x17:
            for (int i = 0; i < cx && i < 256; ++i) {
                vga_.readPalette(bx + i, color);
                for (int j = 0; j < 3; ++j) cpu_.poke(ES, static_cast<uint16_t>(dx + i * 3 + j), color[j]);
            }
            break;
        case 0x18: vga_.out(0x3c6, bx); break;
        case 0x19: cpu_.set(BX, (bx & 0xff00) | vga_.in(0x3c6)); break;
        case 0x1a: cpu_.set(BX, vga_.attribute(20) << 8 | vga_.attribute(16) >> 7); break;
        case 0x1b:
            for (int i = 0; i < cx && i < 256; ++i) {
                vga_.readPalette(bx + i, color);
                color[0] = color[1] = color[2] = (color[0] * 77 + color[1] * 151 + color[2] * 28) >> 8;
                vga_.setPalette(bx + i, color);
            }
            break;
        default: break;
    }
}

void Machine::biosVideo() {
    const uint16_t ax = cpu_.get(AX), bx = cpu_.get(BX), cx = cpu_.get(CX), dx = cpu_.get(DX);
    const int column = ram_.read8(kData + 0x50), row = ram_.read8(kData + 0x51);
    const bool isText = vga_.isText();
    switch (ax >> 8) {
        case 0x00: setVideoMode(ax); break;
        case 0x01: vga_.setCursorLines(cx); ram_.write16(kData + 0x60, cx); break;
        case 0x02: setBiosCursor(dx >> 8, dx); break;
        case 0x03: cpu_.set(DX, ram_.read16(kData + 0x50)); cpu_.set(CX, ram_.read16(kData + 0x60)); break;
        case 0x05: {
            const uint16_t start = isText ? (ax & 3) * 0x800 : (ax & 7) * ram_.read16(kData + 0x4c);
            vga_.setStart(start);
            ram_.write16(kData + 0x4e, isText ? start * 2 : start);
            ram_.write8(kData + 0x62, ax & 7);
            break;
        }
        case 0x06: case 0x07: scroll(cx >> 8, cx & 0xff, dx >> 8, dx & 0xff, ax & 0xff, bx >> 8, ax >> 8 == 7); break;
        case 0x08: cpu_.set(AX, isText ? ram_.read16(kTextMemory + (vga_.start() + row * Vga::kColumns + column) * 2) : readCharacter(column, row)); break;
        case 0x09: case 0x0a:
            for (int i = 0; i < cx && i < Vga::kColumns * Vga::kRows; ++i) {
                const int at = column + i, columns = videoColumns();
                if (isText && ax >> 8 == 0x0a) ram_.write8(kTextMemory + (vga_.start() + row * Vga::kColumns + at) * 2, ax);
                else drawCharacter(at % columns, row + at / columns, ax, bx);
            }
            break;
        case 0x0b:
            if (!vga_.isCga()) break;
            if (bx >> 8 == 0) vga_.setAttribute(0, (bx & 7) | (bx & 8) << 1);
            else for (int i = 1; i < 4; ++i) vga_.setAttribute(i, (vga_.attribute(i) & 0x10) | (i * 2 + (bx & 1)));
            break;
        case 0x0c: if (!isText) vga_.setPixel(cx, dx, vga_.has256Colors() ? ax : ax & 0x7f, ax & 0x80 && !vga_.has256Colors()); break;
        case 0x0d: if (!isText) cpu_.set(AX, (ax & 0xff00) | vga_.pixel(cx, dx)); break;
        case 0x0e: typeCharacter(ax); break;
        case 0x0f: cpu_.set(AX, videoColumns() << 8 | ram_.read8(kData + 0x49)); cpu_.set(BX, (bx & 0xff) | ram_.read8(kData + 0x62) << 8); break;
        case 0x10: biosPalette(); break;
        case 0x11: {
            const uint8_t kind = ax;
            uint8_t height = 0;
            if (kind == 0x20 || kind == 0x21) { // Letters of the program
                const int number = kind == 0x20 ? 0x1f : 0x43;
                ram_.write16(number * 4, cpu_.get(BP));
                ram_.write16(number * 4 + 2, cpu_.get(ES));
                if (kind == 0x21) height = cx;
            } else if (kind >= 0x22 && kind <= 0x24) {
                height = kind == 0x22 ? 14 : kind == 0x23 ? 8 : 16;
                ram_.write16(0x43 * 4, kind == 0x22 ? kFont14 : kind == 0x23 ? kFont8 : kFont16);
                ram_.write16(0x43 * 4 + 2, kBiosSegment);
            } else if (kind == 0x30) {
                const uint8_t which = bx >> 8;
                const uint16_t fonts[] = {0, 0, kFont14, kFont8, kFont8Upper, kFont14, kFont16, kFont16};
                const uint32_t vector = which < 2 ? ram_.read32((which ? 0x43 : 0x1f) * 4) : kBiosSegment << 16 | fonts[which & 7];
                cpu_.set(ES, vector >> 16);
                cpu_.set(BP, vector);
                cpu_.set(CX, characterHeight());
                cpu_.set(DX, (dx & 0xff00) | (videoRows() - 1));
            }
            if (height && !isText) { ram_.write16(kData + 0x85, height); ram_.write8(kData + 0x84, vga_.height() / height - 1); }
            break;
        }
        case 0x12:
            if ((bx & 0xff) == 0x10) { cpu_.set(BX, 3); cpu_.set(CX, 9); }
            else if ((bx & 0xff) >= 0x30 && (bx & 0xff) <= 0x36) cpu_.set(AX, 0x1200 | 0x12);
            break;
        case 0x13:
            for (int i = 0; i < cx; ++i) {
                const uint16_t offset = cpu_.get(BP) + i * (ax & 2 ? 2 : 1);
                if (i == 0) setBiosCursor(dx >> 8, dx);
                const uint8_t character = cpu_.peek(ES, offset), color = ax & 2 ? cpu_.peek(ES, static_cast<uint16_t>(offset + 1)) : bx;
                if (character != 7 && character != 8 && character != '\r' && character != '\n') drawCharacter(ram_.read8(kData + 0x50), ram_.read8(kData + 0x51), character, color);
                if (isText || character < 14) typeCharacter(character);
                else {
                    const int next = ram_.read8(kData + 0x50) + 1;
                    setBiosCursor(ram_.read8(kData + 0x51) + next / videoColumns(), next % videoColumns());
                }
            }
            if (!(ax & 1)) setBiosCursor(row, column);
            break;
        case 0x1a: if (!(ax & 0xff)) { cpu_.set(AX, 0x1a); cpu_.set(BX, 8); } break; // VGA with a color screen
        default: break; // Newer screens change the registers here
    }
}
}
