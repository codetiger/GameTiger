#include "vga.h"
#include <cstring>

namespace x86 {
namespace {
constexpr uint32_t kText = 0xb8000, kTextPages = 32, kTextMark = 256;

// Each bit fills the byte of its plane
constexpr uint32_t kPlanes[16] = {
    0x00000000, 0x000000ff, 0x0000ff00, 0x0000ffff, 0x00ff0000, 0x00ff00ff, 0x00ffff00, 0x00ffffff,
    0xff000000, 0xff0000ff, 0xff00ff00, 0xff00ffff, 0xffff0000, 0xffff00ff, 0xffffff00, 0xffffffff};
constexpr uint32_t spread(uint8_t value) { return value * 0x01010101u; }

// What the BIOS of a VGA card writes into its registers
struct Mode {
    uint8_t number, misc, sequencer[4], crtc[25], attributes[20], graphics[9]; // The first of the sequencer is always 3
};
#define EGA_COLORS 0, 1, 2, 3, 4, 5, 0x14, 7, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f
#define CGA_COLORS 0, 1, 2, 3, 4, 5, 6, 7, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17
constexpr Mode kModes[] = {
    {0x03, 0x67, {0x00, 0x03, 0x00, 0x02}, {0x5f, 0x4f, 0x50, 0x82, 0x55, 0x81, 0xbf, 0x1f, 0x00, 0x4f, 0x0d, 0x0e, 0, 0, 0, 0, 0x9c, 0x8e, 0x8f, 0x28, 0x1f, 0x96, 0xb9, 0xa3, 0xff},
        {EGA_COLORS, 0x0c, 0, 0x0f, 8}, {0, 0, 0, 0, 0, 0x10, 0x0e, 0, 0xff}},
    {0x04, 0x63, {0x09, 0x03, 0x00, 0x02}, {0x2d, 0x27, 0x28, 0x90, 0x2b, 0x80, 0xbf, 0x1f, 0x00, 0xc1, 0, 0, 0, 0, 0, 0, 0x9c, 0x8e, 0x8f, 0x14, 0x00, 0x96, 0xb9, 0xa2, 0xff},
        {0, 0x13, 0x15, 0x17, 2, 4, 6, 7, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 1, 0, 3, 0}, {0, 0, 0, 0, 0, 0x30, 0x0f, 0, 0xff}},
    {0x06, 0x63, {0x01, 0x01, 0x00, 0x06}, {0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0xc1, 0, 0, 0, 0, 0, 0, 0x9c, 0x8e, 0x8f, 0x28, 0x00, 0x96, 0xb9, 0xc2, 0xff},
        {0, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 0x17, 1, 0, 1, 0}, {0, 0, 0, 0, 0, 0, 0x0d, 0, 0xff}},
    {0x0d, 0x63, {0x09, 0x0f, 0x00, 0x06}, {0x2d, 0x27, 0x28, 0x90, 0x2b, 0x80, 0xbf, 0x1f, 0x00, 0xc0, 0, 0, 0, 0, 0, 0, 0x9c, 0x8e, 0x8f, 0x14, 0x00, 0x96, 0xb9, 0xe3, 0xff},
        {CGA_COLORS, 1, 0, 0x0f, 0}, {0, 0, 0, 0, 0, 0, 5, 0x0f, 0xff}},
    {0x0e, 0x63, {0x01, 0x0f, 0x00, 0x06}, {0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0xc0, 0, 0, 0, 0, 0, 0, 0x9c, 0x8e, 0x8f, 0x28, 0x00, 0x96, 0xb9, 0xe3, 0xff},
        {CGA_COLORS, 1, 0, 0x0f, 0}, {0, 0, 0, 0, 0, 0, 5, 0x0f, 0xff}},
    {0x10, 0xa3, {0x01, 0x0f, 0x00, 0x06}, {0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0x40, 0, 0, 0, 0, 0, 0, 0x83, 0x85, 0x5d, 0x28, 0x0f, 0x63, 0xba, 0xe3, 0xff},
        {EGA_COLORS, 1, 0, 0x0f, 0}, {0, 0, 0, 0, 0, 0, 5, 0x0f, 0xff}},
    {0x12, 0xe3, {0x01, 0x0f, 0x00, 0x06}, {0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0x0b, 0x3e, 0x00, 0x40, 0, 0, 0, 0, 0, 0, 0xea, 0x8c, 0xdf, 0x28, 0x00, 0xe7, 0x04, 0xe3, 0xff},
        {EGA_COLORS, 1, 0, 0x0f, 0}, {0, 0, 0, 0, 0, 0, 5, 0x0f, 0xff}},
    {0x13, 0x63, {0x01, 0x0f, 0x00, 0x0e}, {0x5f, 0x4f, 0x50, 0x82, 0x54, 0x80, 0xbf, 0x1f, 0x00, 0x41, 0, 0, 0, 0, 0, 0, 0x9c, 0x8e, 0x8f, 0x28, 0x40, 0x96, 0xb9, 0xa3, 0xff},
        {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0x41, 0, 0x0f, 0}, {0, 0, 0, 0, 0, 0x40, 5, 0x0f, 0xff}},
};
// The other numbers only differ in things that do not matter here
constexpr uint8_t sameMode(uint8_t mode) { return mode < 3 ? 3 : mode == 5 ? 4 : mode == 0x11 ? 0x12 : mode; }

// The colors that a mode starts with
void defaultColor(uint8_t mode, int index, uint8_t *color) {
    const auto set = [&](uint8_t red, uint8_t green, uint8_t blue) { color[0] = red; color[1] = green; color[2] = blue; };
    const auto cga = [&](int number, bool isBright) {
        const uint8_t low = isBright ? 21 : 0;
        set((number & 4 ? 42 : 0) + low, (number & 2 ? 42 : 0) + low, (number & 1 ? 42 : 0) + low);
        if (number == 6 && !isBright) color[1] = 21; // Brown
    };
    set(0, 0, 0);
    if (mode != 0x13) {
        if (index >= 64) return;
        if (mode == 4 || mode == 6 || mode == 0x0d || mode == 0x0e) cga(index & 7, index & 0x10);
        else set((index & 4 ? 42 : 0) + (index & 32 ? 21 : 0), (index & 2 ? 42 : 0) + (index & 16 ? 21 : 0), (index & 1 ? 42 : 0) + (index & 8 ? 21 : 0));
    } else if (index < 16) cga(index & 7, index & 8);
    else if (index < 32) {
        static constexpr uint8_t kGrays[16] = {0, 5, 8, 11, 14, 17, 20, 24, 28, 32, 36, 40, 45, 50, 56, 63};
        set(kGrays[index & 15], kGrays[index & 15], kGrays[index & 15]);
    } else if (index < 248) {
        // Circles with 24 colors, in three brightnesses with three saturations each
        static constexpr uint8_t kLevels[9][5] = {{0, 16, 31, 47, 63}, {31, 39, 47, 55, 63}, {45, 49, 54, 58, 63},
            {0, 7, 14, 21, 28}, {14, 17, 21, 24, 28}, {20, 22, 24, 26, 28}, {0, 4, 8, 12, 16}, {8, 10, 12, 14, 16}, {11, 12, 13, 15, 16}};
        const uint8_t *levels = kLevels[(index - 32) / 24];
        const int angle = (index - 32) % 24; // From blue over red and green
        const auto level = [&](int from) { // Rises for 4 steps, stays for 8, falls for 4
            const int step = (angle - from + 24) % 24;
            return levels[step <= 4 ? step : step <= 12 ? 4 : step <= 16 ? 16 - step : 0];
        };
        set(level(0), level(8), level(16));
    }
}
}

struct Vga::Registers {
    uint8_t sequencer[5], crtc[25], graphics[9], attributes[21], misc, sequencerIndex, crtcIndex, graphicsIndex, attributeIndex,
        attributeData, paletteMask, paletteRead, paletteWrite, paletteStep, paletteReads;
    uint32_t latch;
    uint8_t palette[256][3];
};

void Vga::save() {
    static_assert(sizeof(Registers) <= RamPager::kPageSize);
    Registers registers{};
    const auto copy = [](auto &to, const auto &from) { std::memcpy(to, from, sizeof(to)); };
    copy(registers.sequencer, sequencer_); copy(registers.crtc, crtc_); copy(registers.graphics, graphics_);
    copy(registers.attributes, attributes_); copy(registers.palette, palette_);
    registers.misc = misc_; registers.sequencerIndex = sequencerIndex_; registers.crtcIndex = crtcIndex_;
    registers.graphicsIndex = graphicsIndex_; registers.attributeIndex = attributeIndex_; registers.attributeData = attributeData_;
    registers.paletteMask = paletteMask_; registers.paletteRead = paletteRead_; registers.paletteWrite = paletteWrite_;
    registers.paletteStep = paletteStep_; registers.paletteReads = paletteReads_; registers.latch = latch_;
    std::memcpy(ram_.writable(RamPager::kVideoState), &registers, sizeof(registers));
}
void Vga::restore() {
    Registers registers;
    std::memcpy(&registers, ram_.readable(RamPager::kVideoState), sizeof(registers));
    const auto copy = [](auto &to, const auto &from) { std::memcpy(to, from, sizeof(to)); };
    copy(sequencer_, registers.sequencer); copy(crtc_, registers.crtc); copy(graphics_, registers.graphics);
    copy(attributes_, registers.attributes); copy(palette_, registers.palette);
    misc_ = registers.misc; sequencerIndex_ = registers.sequencerIndex; crtcIndex_ = registers.crtcIndex;
    graphicsIndex_ = registers.graphicsIndex; attributeIndex_ = registers.attributeIndex; attributeData_ = registers.attributeData;
    paletteMask_ = registers.paletteMask; paletteRead_ = registers.paletteRead; paletteWrite_ = registers.paletteWrite;
    paletteStep_ = registers.paletteStep; paletteReads_ = registers.paletteReads; latch_ = registers.latch;
    updateColors();
}

// ---- Modes ----

bool Vga::hasMode(uint8_t mode) {
    for (const Mode &other : kModes) if (other.number == sameMode(mode)) return true;
    return false;
}
bool Vga::setMode(uint8_t mode, bool isCleared) {
    for (const Mode &found : kModes) {
        if (found.number != sameMode(mode)) continue;
        misc_ = found.misc;
        sequencer_[0] = 3;
        std::memcpy(sequencer_ + 1, found.sequencer, 4);
        std::memcpy(crtc_, found.crtc, sizeof(crtc_));
        std::memcpy(graphics_, found.graphics, sizeof(graphics_));
        std::memcpy(attributes_, found.attributes, 20);
        attributes_[20] = 0;
        if (mode == 0x11) for (int i = 1; i < 16; ++i) attributes_[i] = 0x3f; // Only black and white
        attributeIndex_ = 0x20;
        attributeData_ = false;
        paletteMask_ = 0xff;
        for (int i = 0; i < 256; ++i) defaultColor(found.number, i, palette_[i]);
        updateColors();
        cpu_.forgetWindows();
        if (isCleared && found.number != 3) clear();
        return true;
    }
    return false;
}
void Vga::clear() {
    const bool isCga = this->isCga();
    for (uint32_t i = 0; i < (isCga ? 16u : 256u); ++i)
        std::memset(ram_.writable((isCga ? kText : RamPager::kVideo) + i * RamPager::kPageSize), 0, RamPager::kPageSize);
    isStale_ = true;
}
void Vga::setStart(uint16_t start) {
    crtc_[12] = start >> 8; crtc_[13] = start;
    isStale_ = true;
}
int Vga::width() const { return (crtc_[1] + 1) * (has256Colors() ? 4 : 8); }
int Vga::height() const {
    const int lines = (crtc_[18] | (crtc_[7] & 2) << 7 | (crtc_[7] & 0x40) << 3) + 1, repeat = ((crtc_[9] & 31) + 1) * (crtc_[9] & 0x80 ? 2 : 1);
    return lines / repeat * (isCga() ? 2 : 1); // There, each row has two lines
}

// ---- Ports ----

void Vga::setRegister(uint8_t *registers, uint8_t index, uint8_t value) {
    if (registers[index] == value) return;
    const bool wasPlain = isPlain();
    const uint8_t area = graphics_[6];
    registers[index] = value;
    if (registers == attributes_) { updateColors(); return; }
    if (wasPlain != isPlain() || area != graphics_[6]) cpu_.forgetWindows();
    // The others change how the memory is used by the CPU, but not what is visible
    if (registers == crtc_ ? index != 10 && index != 11 && index != 14 && index != 15 && index != 17 : area != graphics_[6]) isStale_ = true;
}
uint8_t Vga::in(uint16_t port) {
    switch (port) {
        case 0x3c0: return attributeIndex_;
        case 0x3c1: return (attributeIndex_ & 31) < sizeof(attributes_) ? attributes_[attributeIndex_ & 31] : 0;
        case 0x3c2: return 0x10; // A color screen
        case 0x3c4: return sequencerIndex_;
        case 0x3c5: return sequencerIndex_ < sizeof(sequencer_) ? sequencer_[sequencerIndex_] : 0;
        case 0x3c6: return paletteMask_;
        case 0x3c7: return paletteReads_ ? 3 : 0;
        case 0x3c8: return paletteWrite_;
        case 0x3c9: {
            const uint8_t value = palette_[paletteRead_][paletteStep_];
            if (++paletteStep_ == 3) { paletteStep_ = 0; ++paletteRead_; }
            return value;
        }
        case 0x3ca: return 0;
        case 0x3cc: return misc_;
        case 0x3ce: return graphicsIndex_;
        case 0x3cf: return graphicsIndex_ < sizeof(graphics_) ? graphics_[graphicsIndex_] : 0;
        case 0x3d4: return crtcIndex_;
        case 0x3d5: return crtcIndex_ < sizeof(crtc_) ? crtc_[crtcIndex_] : 0;
        case 0x3da: // Between two pictures, and not
            attributeData_ = false;
            return ++statusReads_ & 1 ? 9 : 0;
        default: return 0xff;
    }
}
void Vga::out(uint16_t port, uint8_t value) {
    switch (port) {
        case 0x3c0:
            if (!attributeData_) attributeIndex_ = value;
            else if ((attributeIndex_ & 31) < sizeof(attributes_)) setRegister(attributes_, attributeIndex_ & 31, value);
            attributeData_ = !attributeData_;
            break;
        case 0x3c2: misc_ = value; break;
        case 0x3c4: sequencerIndex_ = value; break;
        case 0x3c5: if (sequencerIndex_ < sizeof(sequencer_)) setRegister(sequencer_, sequencerIndex_, value); break;
        case 0x3c6: if (paletteMask_ != value) { paletteMask_ = value; updateColors(); } break;
        case 0x3c7: paletteRead_ = value; paletteStep_ = 0; paletteReads_ = true; break;
        case 0x3c8: paletteWrite_ = value; paletteStep_ = 0; paletteReads_ = false; break;
        case 0x3c9: {
            uint8_t &old = palette_[paletteWrite_][paletteStep_];
            old = value & 63;
            if (++paletteStep_ == 3) { paletteStep_ = 0; ++paletteWrite_; updateColors(); }
            break;
        }
        case 0x3ce: graphicsIndex_ = value; break;
        case 0x3cf: if (graphicsIndex_ < sizeof(graphics_)) setRegister(graphics_, graphicsIndex_, value); break;
        case 0x3d4: crtcIndex_ = value; break;
        case 0x3d5:
            if (crtcIndex_ >= sizeof(crtc_)) break;
            if (crtcIndex_ < 8 && crtc_[17] & 0x80) { // Locked, except for one bit
                if (crtcIndex_ == 7) setRegister(crtc_, 7, (crtc_[7] & ~0x10) | (value & 0x10));
                break;
            }
            setRegister(crtc_, crtcIndex_, value);
            break;
        default: break;
    }
}

// ---- Memory ----

bool Vga::isPlain() const {
    return isLinear() && !(graphics_[5] & 3) && !graphics_[1] && !(graphics_[3] & 0x1f) && graphics_[8] == 0xff && (sequencer_[2] & 15) == 15;
}
uint8_t *Vga::map(uint32_t address, bool isWrite) {
    const uint8_t area = graphics_[6] >> 2 & 3;
    if (address >= kText) {
        if (area != 3) return nullptr;
        if (!isWrite) return const_cast<uint8_t *>(ram_.readable(address));
        mark(kTextMark + ((address - kText) >> RamPager::kPageBits));
        return ram_.writable(address);
    }
    if (area > 1 || address >= 0xb0000 || !isPlain()) return nullptr;
    const uint32_t offset = address - 0xa0000;
    if (!isWrite) return const_cast<uint8_t *>(ram_.readable(RamPager::kVideo + offset));
    mark(offset >> RamPager::kPageBits);
    return ram_.writable(RamPager::kVideo + offset);
}
uint32_t *Vga::planes(uint32_t offset, bool isWrite) {
    offset *= 4;
    if (!isWrite) return reinterpret_cast<uint32_t *>(const_cast<uint8_t *>(ram_.readable(RamPager::kVideo + offset)));
    mark(offset >> RamPager::kPageBits);
    return reinterpret_cast<uint32_t *>(ram_.writable(RamPager::kVideo + offset));
}
uint8_t Vga::loadByte(uint32_t address) {
    if (address >= 0xb0000 || (graphics_[6] & 8)) return 0xff;
    const uint32_t offset = address - 0xa0000;
    if (isLinear()) {
        latch_ = *planes(offset >> 2, false);
        return latch_ >> (offset & 3) * 8;
    }
    latch_ = *planes(offset, false);
    if (!(graphics_[5] & 8)) return latch_ >> (graphics_[4] & 3) * 8;
    // Which pixels have a color
    const uint32_t different = (latch_ ^ kPlanes[graphics_[2] & 15]) & kPlanes[graphics_[7] & 15];
    return ~(different | different >> 8 | different >> 16 | different >> 24);
}
void Vga::saveByte(uint32_t address, uint8_t value) {
    if (address >= 0xb0000 || (graphics_[6] & 8)) return;
    uint32_t offset = address - 0xa0000, enabled = kPlanes[sequencer_[2] & 15];
    if (isLinear()) { enabled &= 0xffu << (offset & 3) * 8; offset >>= 2; }
    uint32_t bits = spread(graphics_[8]), data;
    const uint8_t mode = graphics_[5] & 3, turn = graphics_[3] & 7;
    if (mode == 1) data = latch_;
    else {
        if (mode == 2) data = kPlanes[value & 15];
        else {
            value = value >> turn | value << (8 - turn);
            if (mode == 3) { bits &= spread(value); data = kPlanes[graphics_[0] & 15]; }
            else {
                const uint32_t fixed = kPlanes[graphics_[1] & 15];
                data = (spread(value) & ~fixed) | (kPlanes[graphics_[0] & 15] & fixed);
            }
        }
        switch (graphics_[3] >> 3 & 3) {
            case 1: data &= latch_; break;
            case 2: data |= latch_; break;
            case 3: data ^= latch_; break;
            default: break;
        }
        data = (data & bits) | (latch_ & ~bits);
    }
    lastOffset_ = offset;
    uint32_t *target = planes(offset, true);
    *target = (*target & ~enabled) | (data & enabled);
}
uint32_t Vga::load(uint32_t address, uint32_t size) {
    uint32_t value = 0;
    for (uint32_t i = 0; i < size; ++i) value |= static_cast<uint32_t>(loadByte(address + i)) << i * 8;
    return value;
}
void Vga::save(uint32_t address, uint32_t size, uint32_t value) {
    for (uint32_t i = 0; i < size; ++i) saveByte(address + i, value >> i * 8);
}

// ---- Text ----

void Vga::readRow(int row, uint16_t *cells) {
    const uint32_t start = this->start() + row * kColumns;
    const uint8_t *page = nullptr;
    for (int i = 0; i < kColumns; ++i) {
        const uint32_t offset = ((start + i) & 0x3fff) * 2, index = offset & (RamPager::kPageSize - 1);
        if (!page || index == 0) page = ram_.readable(kText + offset - index);
        cells[i] = page[index] | page[index + 1] << 8;
    }
}
Vga::Cursor Vga::cursor() const {
    const int position = (crtc_[14] << 8 | crtc_[15]) - start();
    const bool visible = position >= 0 && position < kColumns * kRows && !(crtc_[10] & 0x20) && (crtc_[10] & 31) <= (crtc_[11] & 31);
    return {static_cast<uint8_t>(visible ? position % kColumns : 0), static_cast<uint8_t>(visible ? position / kColumns : 0), visible};
}

// ---- Pictures ----

uint16_t Vga::color(uint8_t index) const {
    const uint8_t *color = palette_[index & paletteMask_];
    return (color[0] >> 1) << 11 | color[1] << 5 | color[2] >> 1;
}
void Vga::updateColors() {
    for (int i = 0; i < 16; ++i) {
        uint8_t index = attributes_[i & attributes_[18]] & 63;
        if (attributes_[16] & 0x80) index = (index & 15) | (attributes_[20] & 3) << 4;
        colors_[i] = color(index | (attributes_[20] & 12) << 4);
    }
    isStale_ = true;
}
bool Vga::beginFrame() {
    bool isChanged = isStale_;
    for (int i = 0; i < kMarks; ++i) {
        changed_[i] = isStale_ ? ~0u : marks_[i];
        if (marks_[i]) isChanged = true;
        marks_[i] = 0;
    }
    isRedrawn_ = isStale_;
    isStale_ = false;
    // The next access of the CPU leaves a mark again
    if (isChanged && (isLinear() || (graphics_[6] & 12) == 12)) cpu_.forgetWindows();
    return isChanged;
}
// The address of its first 8 pixels, or of its first byte at B8000h
uint32_t Vga::findLine(int line) const {
    uint32_t start = this->start();
    if (isCga()) return (start * 2 + (line >> 1) * pitch() * (crtc_[23] & 0x40 ? 1 : 2) + (line & 1) * 0x2000) & 0x7fff;
    const int repeat = ((crtc_[9] & 31) + 1) * (crtc_[9] & 0x80 ? 2 : 1), split = crtc_[24] | (crtc_[7] & 0x10) << 4 | (crtc_[9] & 0x40) << 3;
    // The lower part of the screen can start at 0
    if (line * repeat > split) { line -= split / repeat + 1; start = 0; }
    return (start + line * pitch()) & 0xffff;
}
bool Vga::isLineChanged(int line) const {
    const uint32_t address = findLine(line), first = isCga() ? kTextMark + (address >> RamPager::kPageBits) : address * 4 >> RamPager::kPageBits;
    const uint32_t last = isCga() ? kTextMark + ((address + 79) >> RamPager::kPageBits & (kTextPages - 1)) : ((address + width() / (has256Colors() ? 4 : 8) - 1) * 4 >> RamPager::kPageBits) & 255;
    return (changed_[first >> 5] >> (first & 31) | changed_[last >> 5] >> (last & 31)) & 1;
}
bool Vga::lastChange(int &x, int &y) {
    const uint32_t offset = (lastOffset_ - start()) & 0xffff;
    if (lastOffset_ == kNoOffset || isText() || has256Colors() || pitch() == 0 || offset / pitch() >= static_cast<uint32_t>(height())) return false;
    x = offset % pitch() * 8;
    y = offset / pitch();
    lastOffset_ = kNoOffset;
    return true;
}
void Vga::readColors(int cell, uint16_t *colors) {
    if (isCga()) {
        const bool hasTwoBits = graphics_[5] & 0x20;
        const uint32_t address = kText + ((lineAddress_ + cell * (hasTwoBits ? 2 : 1)) & 0x7fff);
        if (hasTwoBits) {
            const uint32_t bits = ram_.read8(address) << 8 | ram_.read8(address + 1);
            for (int i = 0; i < 8; ++i) colors[i] = colors_[bits >> (14 - i * 2) & 3];
        } else {
            const uint8_t bits = ram_.read8(address);
            for (int i = 0; i < 8; ++i) colors[i] = colors_[bits >> (7 - i) & 1];
        }
    } else if (has256Colors()) {
        for (int half = 0; half < 2; ++half) {
            const uint32_t pixels = *planes((lineAddress_ + cell * 2 + half) & 0xffff, false);
            for (int i = 0; i < 4; ++i) colors[half * 4 + i] = color(pixels >> i * 8);
        }
    } else {
        const uint32_t bits = *planes((lineAddress_ + cell) & 0xffff, false);
        if (bits == 0) { for (int i = 0; i < 8; ++i) colors[i] = colors_[0]; return; }
        for (int i = 0; i < 8; ++i) {
            const uint32_t pixel = bits >> (7 - i);
            colors[i] = colors_[(pixel & 1) | (pixel >> 7 & 2) | (pixel >> 14 & 4) | (pixel >> 21 & 8)];
        }
    }
}

// ---- For the BIOS ----

uint8_t Vga::pixel(int x, int y) {
    if (x < 0 || y < 0 || x >= width() || y >= height()) return 0;
    const uint32_t line = findLine(y);
    if (isCga()) return graphics_[5] & 0x20 ? ram_.read8(kText + line + x / 4) >> (6 - x % 4 * 2) & 3 : ram_.read8(kText + line + x / 8) >> (7 - x % 8) & 1;
    if (has256Colors()) return *planes((line + x / 4) & 0xffff, false) >> x % 4 * 8;
    const uint32_t bits = *planes((line + x / 8) & 0xffff, false) >> (7 - x % 8);
    return (bits & 1) | (bits >> 7 & 2) | (bits >> 14 & 4) | (bits >> 21 & 8);
}
void Vga::setPixel(int x, int y, uint8_t color, bool isXor) {
    if (x < 0 || y < 0 || x >= width() || y >= height()) return;
    const uint32_t line = findLine(y);
    if (isCga()) {
        const bool hasTwoBits = graphics_[5] & 0x20;
        const uint32_t address = kText + line + x / (hasTwoBits ? 4 : 8), shift = hasTwoBits ? 6 - x % 4 * 2 : 7 - x % 8, mask = (hasTwoBits ? 3u : 1u) << shift;
        const uint8_t old = ram_.read8(address), value = color << shift & mask;
        ram_.write8(address, isXor ? old ^ value : (old & ~mask) | value);
        mark(kTextMark + ((address - kText) >> RamPager::kPageBits));
        return;
    }
    uint32_t mask, value;
    if (has256Colors()) { mask = 0xffu << x % 4 * 8; value = spread(color); }
    else { mask = spread(0x80 >> x % 8); value = kPlanes[color & 15]; }
    uint32_t *target = planes((line + x / (has256Colors() ? 4 : 8)) & 0xffff, true);
    *target = isXor ? *target ^ (value & mask) : (*target & ~mask) | (value & mask);
}
void Vga::copyLine(int to, int from, int cell, int cells) {
    if (isCga()) {
        for (int x = cell * 8; x < (cell + cells) * 8; ++x) setPixel(x, to, pixel(x, from), false);
        return;
    }
    const int each = has256Colors() ? 2 : 1;
    const uint32_t source = findLine(from) + cell * each, target = findLine(to) + cell * each;
    for (int i = 0; i < cells * each; ++i) {
        const uint32_t value = *planes((source + i) & 0xffff, false);
        *planes((target + i) & 0xffff, true) = value;
    }
}
void Vga::fillLine(int line, int cell, int cells, uint8_t color) {
    for (int x = cell * 8; x < (cell + cells) * 8; ++x) setPixel(x, line, color, false);
}
void Vga::setAttribute(uint8_t index, uint8_t value) { if (index < sizeof(attributes_)) setRegister(attributes_, index, value); }
void Vga::readPalette(uint8_t index, uint8_t *color) const { std::memcpy(color, palette_[index], 3); }
void Vga::setPalette(uint8_t index, const uint8_t *color) {
    for (int i = 0; i < 3; ++i) palette_[index][i] = color[i] & 63;
    updateColors();
}
}
