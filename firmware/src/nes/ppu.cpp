// The picture chip

#include <string.h>

#include "nes/nes_private.h"

#define SHOW_BACKGROUND 0x08
#define SHOW_SPRITES 0x10

// The 64 colors, as 0xRRGGBB
static const uint32_t baseColors[64] = {
    0x626262, 0x001FB2, 0x2404C8, 0x5200B2, 0x730076, 0x800024, 0x730B00, 0x522800, 0x244400, 0x005700, 0x005C00, 0x005324, 0x003C76, 0x000000, 0x000000, 0x000000,
    0xABABAB, 0x0D57FF, 0x4B30FF, 0x8A13FF, 0xBC08D6, 0xD21269, 0xC72E00, 0x9D5400, 0x607B00, 0x209800, 0x00A300, 0x009942, 0x007DB4, 0x000000, 0x000000, 0x000000,
    0xFFFFFF, 0x53AEFF, 0x9085FF, 0xD365FF, 0xFF57FF, 0xFF5DCF, 0xFF7757, 0xFA9E00, 0xBDC700, 0x7AE700, 0x43F611, 0x26EF7E, 0x2CD5F6, 0x4E4E4E, 0x000000, 0x000000,
    0xFFFFFF, 0xB6E1FF, 0xCED1FF, 0xE9C3FF, 0xFFBCFF, 0xFFBDF4, 0xFFC6C3, 0xFFD59A, 0xE9E681, 0xCEF481, 0xB6FB9A, 0xA9FAC3, 0xA9F0F4, 0xB8B8B8, 0x000000, 0x000000,
};

// In the format of the display, with red in the lowest bits
static uint16_t getColor(const Nes &nes, uint8_t index) {
    if(nes.mask & 1)
        index &= 0x30;
    const uint32_t color = baseColors[index & 63];
    uint32_t red = color >> 16, green = color >> 8 & 0xff, blue = color & 0xff;
    // Each of these bits makes the other two colors darker
    if(nes.mask & 0xe0 && (index & 15) < 14) {
        if(nes.mask & 0x20)
            green = green * 13 / 16, blue = blue * 13 / 16;
        if(nes.mask & 0x40)
            red = red * 13 / 16, blue = blue * 13 / 16;
        if(nes.mask & 0x80)
            red = red * 13 / 16, green = green * 13 / 16;
    }
    return red >> 3 | green >> 2 << 5 | blue >> 3 << 11;
}

static void updateColors(Nes &nes) {
    for (int i = 0; i < 32; i++)
        nes.colors[i] = getColor(nes, nes.palette[i & 3 ? i : 0]);
}

uint8_t nesReadPicture(Nes &nes, uint32_t address) {
    switch(address & 7) {
        case 2: {
            const uint8_t value = nes.status | (nes.openBus & 0x1f);
            nes.status &= 0x7f;
            nes.isSecondWrite = false;
            return nes.openBus = value;
        }
        case 4:
            return nes.openBus = nes.oam[nes.oamAddress];
        case 7: {
            const uint32_t v = nes.v & 0x3fff;
            nes.v = (nes.v + (nes.control & 4 ? 32 : 1)) & 0x7fff;
            uint8_t value = nes.readBuffer;
            if(v < 0x2000)
                nes.readBuffer = *nesFind(nes.chr[v >> 10], v);
            else {
                nes.readBuffer = nes.names[v >> 10 & 3][v & 0x3ff];
                if(v >= 0x3f00)
                    value = nes.palette[(v & 3) == 0 ? v & 0x0f : v & 0x1f];
            }
            return nes.openBus = value;
        }
    }
    return nes.openBus;
}

static void writeMemory(Nes &nes, uint8_t value) {
    const uint32_t v = nes.v & 0x3fff;
    nes.v = (nes.v + (nes.control & 4 ? 32 : 1)) & 0x7fff;
    if(v < 0x2000) {
        if(nes.chrRam != NULL)
            *(uint8_t*)nesFind(nes.chr[v >> 10], v) = value;
    } else if(v < 0x3f00)
        nes.names[v >> 10 & 3][v & 0x3ff] = value;
    else {
        // The first color of each sprite palette is the one of the background
        const uint32_t index = (v & 3) == 0 ? v & 0x0f : v & 0x1f;
        nes.palette[index] = value & 63;
        if(index == 0)
            updateColors(nes);
        else if(index & 3)
            nes.colors[index] = getColor(nes, value & 63);
    }
}

void nesWritePicture(Nes &nes, uint32_t address, uint8_t value) {
    nes.openBus = value;
    switch(address & 7) {
        case 0:
            // Turning this on after the picture has ended also causes the interrupt
            if(value & ~nes.control & nes.status & 0x80) {
                nes.nmi = true;
                nes.deadline = nes.clock;
            }
            if((value ^ nes.control) & 0x20)
                nes.spritesChanged = true;
            nes.control = value;
            nes.t = (nes.t & ~0x0c00) | (value & 3) << 10;
            break;
        case 1: {
            const uint8_t change = value ^ nes.mask;
            nes.mask = value;
            if(change & 0xe1)
                updateColors(nes);
            break;
        }
        case 3:
            nes.oamAddress = value;
            break;
        case 4:
            nes.oam[nes.oamAddress++] = value;
            nes.spritesChanged = true;
            break;
        case 5:
            if(!nes.isSecondWrite) {
                nes.t = (nes.t & ~0x001f) | value >> 3;
                nes.fineX = value & 7;
            } else
                nes.t = (nes.t & ~0x73e0) | (value & 7) << 12 | (value & 0xf8) << 2;
            nes.isSecondWrite = !nes.isSecondWrite;
            break;
        case 6:
            if(!nes.isSecondWrite)
                nes.t = (nes.t & 0x00ff) | (value & 0x3f) << 8;
            else {
                nes.t = (nes.t & 0x7f00) | value;
                // The chip that counts lines only sees one bit of the address change
                if(nes.hasLineCounter && nes.t & ~nes.v & 0x1000)
                    nesCountLine(nes);
                nes.v = nes.t;
            }
            nes.isSecondWrite = !nes.isSecondWrite;
            break;
        case 7:
            writeMemory(nes, value);
            break;
    }
}

// Spreads the bits of a byte, so that two of them make 8 pixels of 2 bits. The leftmost
// pixel is in the highest bits.
#define S1(n) ((n) & 1) | ((n) & 2) << 1 | ((n) & 4) << 2 | ((n) & 8) << 3 | ((n) & 16) << 4 | ((n) & 32) << 5 | ((n) & 64) << 6 | ((n) & 128) << 7
#define S4(n) S1(n), S1(n + 1), S1(n + 2), S1(n + 3)
#define S16(n) S4(n), S4(n + 4), S4(n + 8), S4(n + 12)
#define S64(n) S16(n), S16(n + 16), S16(n + 32), S16(n + 48)
static const uint16_t NES_DATA spread[256] = {S64(0), S64(64), S64(128), S64(192)};

// Finds the first 8 sprites of all lines. That is faster than looking at all 64 of them
// for each line.
static void NES_CODE sortSprites(Nes &nes) {
    nes.spritesChanged = false;
    for (int i = 0; i < NES_HEIGHT; i++)
        nes.spriteCount[i] = 0;
    const int height = nes.control & 0x20 ? 16 : 8;
    for (int i = 0; i < 64; i++) {
        const int top = nes.oam[i * 4] + 1;
        const int bottom = top + height < NES_HEIGHT ? top + height : NES_HEIGHT;
        for (int line = top; line < bottom; line++) {
            const int count = nes.spriteCount[line];
            if(count < 8)
                nes.lineSprites[line][count] = i;
            if(count < 9)
                nes.spriteCount[line] = count + 1;
        }
    }
}

// Bit 7 of the solid bits is the leftmost pixel. They start at column -fineX.
static inline void __attribute__((always_inline)) drawTile(uint16_t *out, const uint16_t *colors, uint32_t bits) {
    const uint8_t *base = (const uint8_t*)colors;
#define PIXEL(n, shift) out[n] = *(const uint16_t*)(base + (shift))
    PIXEL(7, bits << 1 & 6);
    PIXEL(6, bits >> 1 & 6);
    PIXEL(5, bits >> 3 & 6);
    PIXEL(4, bits >> 5 & 6);
    PIXEL(3, bits >> 7 & 6);
    PIXEL(2, bits >> 9 & 6);
    PIXEL(1, bits >> 11 & 6);
    PIXEL(0, bits >> 13 & 6);
#undef PIXEL
}

static void NES_CODE drawBackground(Nes &nes, uint16_t *out, uint8_t *solid) {
    const uint32_t v = nes.v, fineX = nes.fineX;
    const uint32_t table = (nes.control & 0x10) << 8 | v >> 12;
    const uint32_t row = v >> 5 & 31;
    uint32_t column = v & 31, page = v >> 10 & 3;
    const uint8_t *names = nes.names[page] + row * 32;
    const uint8_t *attributes = nes.names[page] + 0x3c0 + (row >> 2) * 8;
    const uint32_t rowShift = (row & 2) << 1;
    const uint32_t backdrop = nes.colors[0] | nes.colors[0] << 16;
    uint16_t edge[8];
    const int tiles = fineX > 0 ? 33 : 32;

    for (int i = 0; i < tiles; i++) {
        const uint32_t address = names[column] << 4 | table;
        const uint8_t *data = nesFind(nes.chr[address >> 10], address);
        const uint32_t low = data[0], high = data[8];
        // Only parts of the first and the last tile are visible if they are not aligned
        const bool isEdge = fineX > 0 && (i == 0 || i == 32);
        uint16_t *dest = isEdge ? edge : out;
        solid[i] = low | high;
        if((low | high) == 0) {
            if(((uintptr_t)dest & 2) == 0) {
                uint32_t *words = (uint32_t*)dest;
                words[0] = words[1] = words[2] = words[3] = backdrop;
            } else
                for (int k = 0; k < 8; k++)
                    dest[k] = backdrop;
        } else {
            const uint32_t palette = attributes[column >> 2] >> (rowShift | (column & 2)) & 3;
            drawTile(dest, nes.colors + palette * 4, spread[low] | spread[high] << 1);
        }
        if(isEdge) {
            const int first = i == 0 ? fineX : 0, end = i == 0 ? 8 : fineX;
            for (int k = first; k < end; k++)
                *out++ = edge[k];
        } else
            out += 8;
        if(++column == 32) {
            column = 0;
            page ^= 1;
            names = nes.names[page] + row * 32;
            attributes = nes.names[page] + 0x3c0 + (row >> 2) * 8;
        }
    }
}

// Returns the 8 bits that start at a column
static inline uint32_t getBits(const uint8_t *bits, uint32_t column) {
    const uint8_t *start = bits + (column >> 3);
    return (start[0] << 8 | start[1]) >> (8 - (column & 7)) & 0xff;
}

static void NES_CODE drawSprites(Nes &nes, uint16_t *out, const uint8_t *solid, int line) {
    uint8_t used[34];
    for (int i = 0; i < 34; i++)
        used[i] = 0;
    const int count = nes.spriteCount[line] < 8 ? nes.spriteCount[line] : 8;
    const bool isTall = nes.control & 0x20;
    for (int i = 0; i < count; i++) {
        const int sprite = nes.lineSprites[line][i];
        const uint8_t *entry = nes.oam + sprite * 4;
        const uint32_t attributes = entry[2], x = entry[3];
        uint32_t row = line - 1 - entry[0], tile = entry[1], address;
        if(attributes & 0x80)
            row = (isTall ? 15 : 7) - row;
        if(isTall)
            address = (tile & 1) << 12 | (tile & 0xfe) << 4 | (row & 8) << 1 | (row & 7);
        else
            address = (nes.control & 8) << 9 | tile << 4 | row;
        const uint8_t *data = nesFind(nes.chr[address >> 10], address);
        uint32_t bits = data[0] | data[8];
        if(bits == 0)
            continue;
        uint32_t pixels = spread[data[0]] | spread[data[8]] << 1;
        if(attributes & 0x40) { // Mirrored
            pixels = pixels >> 8 | (pixels & 0xff) << 8;
            pixels = (pixels >> 4 & 0x0f0f) | (pixels & 0x0f0f) << 4;
            pixels = (pixels >> 2 & 0x3333) | (pixels & 0x3333) << 2;
            bits = (bits >> 4) | (bits & 0x0f) << 4;
            bits = (bits >> 2 & 0x33) | (bits & 0x33) << 2;
            bits = (bits >> 1 & 0x55) | (bits & 0x55) << 1;
        }
        if(x < 8 && !(nes.mask & 4))
            bits &= 0xff >> (8 - x);
        if(x > 248)
            bits &= 0xff << (x - 248) & 0xff;

        const uint32_t behind = getBits(solid, x + nes.fineX);
        if(sprite == 0 && nes.hitColumn < 0 && !(nes.status & 0x40)) {
            const uint32_t hits = bits & behind;
            for (int k = 0; k < 8 && hits != 0; k++)
                if(hits & (0x80 >> k)) {
                    if(x + k < 255)
                        nes.hitColumn = x + k;
                    break;
                }
        }
        // The first sprite wins, also if it is behind the background
        uint32_t visible = bits & ~getBits(used, x);
        used[x >> 3] |= bits >> (x & 7);
        used[(x >> 3) + 1] |= bits << (8 - (x & 7));
        if(attributes & 0x20)
            visible &= ~behind;
        const uint16_t *colors = nes.colors + 16 + (attributes & 3) * 4;
        for (uint16_t *dest = out + x; visible != 0; dest++) {
            if(visible & 0x80)
                *dest = colors[pixels >> 14 & 3];
            visible = visible << 1 & 0xff;
            pixels <<= 2;
        }
    }
}

void NES_CODE nesDrawLine(Nes &nes, int line) {
    uint16_t *out = nes.getLine(nes.user, line);
    nes.hitColumn = -1;
    // One bit for each pixel that is not transparent. One more tile, as sprites read
    // two bytes at once.
    uint8_t solid[35];
    solid[32] = solid[33] = solid[34] = 0;
    if(nes.mask & SHOW_BACKGROUND)
        drawBackground(nes, out, solid);
    const int hidden = !(nes.mask & SHOW_BACKGROUND) ? NES_WIDTH : !(nes.mask & 2) ? 8 : 0;
    if(hidden > 0) {
        const uint16_t backdrop = nes.colors[0];
        for (int i = 0; i < hidden; i++)
            out[i] = backdrop;
        if(hidden == NES_WIDTH)
            for (int i = 0; i < 32; i++)
                solid[i] = 0;
        else {
            solid[0] = 0;
            solid[1] &= 0xff >> nes.fineX;
        }
    }
    if(!(nes.mask & (SHOW_BACKGROUND | SHOW_SPRITES)))
        return;
    if(nes.spritesChanged)
        sortSprites(nes);
    if(nes.spriteCount[line] > 8)
        nes.status |= 0x20;
    if(nes.mask & SHOW_SPRITES && nes.spriteCount[line] > 0)
        drawSprites(nes, out, solid, line);
}
