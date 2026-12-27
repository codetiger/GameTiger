// Starts a disk on this computer. Changes of the disk are not kept.
// Usage: boot_test disk.img [seconds] [text to wait for, text to type]...
// Without a disk, it runs a small program that uses the BIOS.
#include "../src/cpu.cpp"
#include "../src/system.cpp"
#include "../src/vga.cpp"
#include "../src/videobios.cpp"
#include "../src/machine.cpp"
#include "../src/ram.cpp"
#include "../src/picture.cpp"
#include <chrono>
#include <string>
#include "check.h"
#include "memorycard.h"

using namespace x86;
struct MemoryDisk : Disk {
    std::vector<uint8_t> data;
    uint32_t reads = 0, writes = 0;
    uint32_t sectors() const override { return data.size() / 512; }
    bool read(uint32_t sector, uint8_t *target, uint32_t count) override {
        ++reads;
        if ((sector + count) * 512ull > data.size()) return false;
        std::memcpy(target, &data[sector * 512], count * 512);
        return true;
    }
    bool write(uint32_t sector, const uint8_t *source, uint32_t count) override {
        ++writes;
        if ((sector + count) * 512ull > data.size()) return false;
        std::memcpy(&data[sector * 512], source, count * 512);
        return true;
    }
};
static RamPager ram;
static MemoryDisk disk;
static MemoryFlash flash;
static Machine machine(ram, disk);
static double seconds = 0;

static std::string screen() {
    std::string text;
    for (int row = 0; row < Vga::kRows; ++row) {
        uint16_t cells[Vga::kColumns];
        machine.vga().readRow(row, cells);
        std::string line;
        for (uint16_t cell : cells) line += (cell & 0xff) >= 32 && (cell & 0xff) < 127 ? static_cast<char>(cell) : (cell & 0xff) ? '#' : ' ';
        while (!line.empty() && line.back() == ' ') line.pop_back();
        text += line + "\n";
    }
    return text;
}
static void run() {
    const uint32_t time = machine.idle() ? 5000 : 1000; // About 0.5 million instructions per second
    machine.run(500, time);
    seconds += time / 1e6;
}
static void type(const std::string &text) {
    static const std::string plain = std::string(kPlain, 57), shifted = std::string(kShifted, 57);
    for (char character : text) {
        if (character == '\n') character = '\r';
        size_t key = plain.find(character);
        const bool shift = key == std::string::npos;
        if (shift) key = shifted.find(character);
        CHECK(key != std::string::npos);
        if (shift) machine.key(0x2a);
        machine.key(key + 1);
        machine.key(0x80 | (key + 1));
        if (shift) machine.key(0xaa);
        for (int i = 0; i < 60; ++i) run();
    }
}
static bool waitFor(const std::string &text, double limit) {
    const double end = seconds + limit;
    while (seconds < end && !machine.problem()) {
        for (int i = 0; i < 20; ++i) run();
        if (screen().find(text) != std::string::npos) return true;
    }
    return false;
}

static void testBios() {
    // Writes a text, waits for a key and shows it, reads its own sector, and stops
    const uint8_t code[] = {0xbe, 0x40, 0x7c, 0xac, 0x84, 0xc0, 0x74, 0x06, 0xb4, 0x0e, 0xcd, 0x10, 0xeb, 0xf5, // print
        0xb4, 0x00, 0xcd, 0x16, 0xb4, 0x0e, 0xcd, 0x10, // key
        0xb8, 0x01, 0x02, 0xbb, 0x00, 0x90, 0xb9, 0x01, 0x00, 0xba, 0x80, 0x00, 0xcd, 0x13, 0x73, 0x02, 0xeb, 0xfe, // read
        0xa1, 0xfe, 0x91, 0xf4, 0xeb, 0xfd};
    disk.data.assign(100 * 512, 0);
    std::memcpy(disk.data.data(), code, sizeof(code));
    std::memcpy(&disk.data[0x40], "Hello PC\r\n", 11);
    CHECK(ram.open(1, false) && !machine.boot() && machine.problem());
    disk.data[510] = 0x55;
    disk.data[511] = 0xaa;
    CHECK(machine.boot() && waitFor("Hello PC", 1));
    for (int i = 0; i < 1000; ++i) run();
    CHECK(machine.idle());
    // Goes on after a break
    machine.save(ram.state());
    CHECK(ram.close(Machine::stateSize(), 1) && ram.open(1, true) && ram.resumed());
    machine.restore(ram.state());
    CHECK(ram.close(Machine::stateSize(), 1) && ram.open(1, true));
    machine.restore(ram.state());
    type("x");
    for (int i = 0; i < 1000; ++i) run();
    CHECK(machine.idle() && machine.cpu().get(AX) == 0xaa55);
    CHECK(ram.close());
}

// Uses the ports of the disk controller like a system does
static void command(uint32_t sector, uint8_t count, uint8_t value) {
    Bus &bus = (Bus &)machine; // The base class is private
    bus.out(0x1f2, count);
    bus.out(0x1f3, sector); bus.out(0x1f4, sector >> 8); bus.out(0x1f5, sector >> 16);
    bus.out(0x1f6, 0xe0 | sector >> 24);
    bus.out(0x1f7, value);
}
static void testDiskController() {
    Bus &bus = (Bus &)machine; // The base class is private
    disk.data.assign(3000 * 512, 0);
    for (size_t i = 0; i < disk.data.size(); ++i) disk.data[i] = i * 7 + i / 512;
    disk.data[510] = 0x55;
    disk.data[511] = 0xaa;
    CHECK(ram.open(1, false) && machine.boot());
    bus.out(0x1f6, 0xa0);
    bus.out(0x1f7, 0xec);
    uint16_t words[256];
    CHECK(bus.in(0x1f7) == 0x58);
    for (auto &word : words) word = bus.in16(0x1f0);
    CHECK(words[60] == 3000 && words[61] == 0 && words[27] == ('G' << 8 | 'a') && bus.in(0x1f7) == 0x50);
    // More than fits into the buffer
    command(5, 20, 0x20);
    for (int i = 0; i < 20 * 256; ++i) {
        CHECK(bus.in(0x3f6) == 0x58);
        const size_t at = 5 * 512 + i * 2;
        CHECK(bus.in16(0x1f0) == (disk.data[at] | disk.data[at + 1] << 8));
    }
    CHECK(bus.in(0x1f7) == 0x50 && !machine.transferring());
    command(100, 20, 0x30);
    for (int i = 0; i < 20 * 256; ++i) { CHECK(machine.transferring()); bus.out16(0x1f0, i); }
    CHECK(bus.in(0x1f7) == 0x50 && !machine.transferring());
    for (int i = 0; i < 20 * 256; ++i) CHECK((disk.data[100 * 512 + i * 2] | disk.data[100 * 512 + i * 2 + 1] << 8) == i);
    command(2990, 11, 0x20); // Past the end
    CHECK(bus.in(0x1f7) & 1 && !machine.transferring());
    bus.out(0x1f6, 0xb0); // No second disk
    CHECK(bus.in(0x1f7) == 0);
    CHECK(ram.close());
}

// The systems of these disks were installed with other numbers of heads and sectors
static void testGeometry() {
    struct { uint8_t heads, sectors; uint32_t size, start; bool isWrong; uint8_t expectedHeads, expectedSectors; } cases[] = {
        {15, 17, 15 * 17 * 200, 17, false, 15, 17}, {64, 32, 64 * 32 * 100, 32, false, 64, 32},
        {64, 32, 64 * 32 * 100, 32, true, 16, 63}};
    for (const auto &c : cases) {
        disk.data.assign(c.size * 512, 0);
        uint8_t *entry = &disk.data[446];
        const uint32_t last = c.size - 1, values[] = {c.start, c.size - c.start};
        entry[1] = c.start / c.sectors; entry[2] = 1;
        entry[4] = 6;
        entry[5] = c.heads - 1;
        entry[6] = c.sectors | (last / (c.heads * c.sectors) >> 8 << 6);
        entry[7] = last / (c.heads * c.sectors) - (c.isWrong ? 1 : 0);
        std::memcpy(entry + 8, values, 8);
        // Asks for the geometry, and for the drive A:, which is empty
        const uint8_t code[] = {0xb4, 0x08, 0xb2, 0x80, 0xcd, 0x13, 0x89, 0xce, 0x89, 0xd7,
            0xb8, 0x01, 0x02, 0xbb, 0x00, 0x90, 0xb9, 0x01, 0x00, 0xba, 0x00, 0x00, 0xcd, 0x13, 0xf4, 0xeb, 0xfd};
        std::memcpy(disk.data.data(), code, sizeof(code));
        disk.data[510] = 0x55;
        disk.data[511] = 0xaa;
        CHECK(ram.open(1, false) && machine.boot());
        for (int i = 0; i < 10; ++i) run();
        CHECK((machine.cpu().get(SI) & 63) == c.expectedSectors && machine.cpu().get(DI) >> 8 == c.expectedHeads - 1);
        CHECK(machine.cpu().get(AX) == 0x8000 && (machine.cpu().flags() & CF));
        CHECK(ram.close());
    }
}

// The codes that programs get from the BIOS
static void testKeys() {
    const uint8_t code[] = {0xb4, 0x00, 0xcd, 0x16, 0xeb, 0xfa};
    disk.data.assign(100 * 512, 0);
    std::memcpy(disk.data.data(), code, sizeof(code));
    disk.data[510] = 0x55;
    disk.data[511] = 0xaa;
    CHECK(ram.open(1, false) && machine.boot());
    constexpr uint8_t kShift = 0x2a, kControl = 0x1d, kAlt = 0x38;
    const struct { uint8_t modifier, key; uint16_t code; } cases[] = {
        {0, 0x1e, 0x1e61}, {kShift, 0x1e, 0x1e41}, {kControl, 0x2e, 0x2e03}, {kAlt, 0x2d, 0x2d00}, {0, 0x3b, 0x3b00}, {0, 0x44, 0x4400},
        {kShift, 0x3b, 0x5400}, {kControl, 0x3c, 0x5f00}, {kAlt, 0x3e, 0x6b00}, {0, 0x58, 0x8600}, {kAlt, 0x57, 0x8b00}, {0, 0x48, 0x4800},
        {kControl, 0x4b, 0x7300}, {kControl, 0x47, 0x7700}, {kAlt, 0x02, 0x7800}, {kShift, 0x0f, 0x0f00}, {kControl, 0x1a, 0x1a1b}, {kControl, 0x1c, 0x1c0a}, {0, 0x53, 0x5300}};
    for (const auto &c : cases) {
        if (c.modifier) machine.key(c.modifier);
        machine.key(c.key);
        machine.key(c.key | 0x80);
        if (c.modifier) machine.key(c.modifier | 0x80);
        for (int i = 0; i < 60; ++i) run();
        // It took the key, and waits for the next one
        CHECK(machine.idle());
        CHECK(ram.read16(0x41e + (&c - cases) % 16 * 2) == c.code);
    }
    CHECK(ram.close());
}

static void startCode(const void *code, size_t size) {
    disk.data.assign(100 * 512, 0);
    std::memcpy(disk.data.data(), code, size);
    disk.data[510] = 0x55;
    disk.data[511] = 0xaa;
    CHECK(ram.open(1, false) && machine.boot());
}

static void testVga() {
    const uint8_t code[] = {0xf4, 0xeb, 0xfd};
    startCode(code, sizeof(code));
    Bus &bus = (Bus &)machine;
    Vga &vga = machine.vga();
    const auto set = [&](uint16_t port, uint8_t index, uint8_t value) { bus.out(port, index); bus.out(port + 1, value); };
    const struct { uint8_t mode; int width, height, colors; } modes[] = {{4, 320, 200, 4}, {5, 320, 200, 4}, {6, 640, 200, 2},
        {0x0d, 320, 200, 16}, {0x0e, 640, 200, 16}, {0x10, 640, 350, 16}, {0x11, 640, 480, 2}, {0x12, 640, 480, 16}, {0x13, 320, 200, 256}};
    for (const auto &mode : modes) {
        CHECK(vga.setMode(mode.mode, true) && !vga.isText() && vga.width() == mode.width && vga.height() == mode.height);
        // Each pixel has its own place
        for (int y = 0; y < mode.height; y += 7) for (int x = y % 3; x < mode.width; x += 13) vga.setPixel(x, y, (x * 5 + y) % mode.colors, false);
        for (int y = 0; y < mode.height; y += 7) for (int x = y % 3; x < mode.width; x += 13) CHECK(vga.pixel(x, y) == (x * 5 + y) % mode.colors);
        // The BIOS clears all of it
        vga.setMode(mode.mode, true);
        for (int y = 0; y < mode.height; y += 7) for (int x = y % 3; x < mode.width; x += 13) CHECK(vga.pixel(x, y) == 0);
    }
    CHECK(!vga.hasMode(0x20));

    // The CGA card has the even lines first
    vga.setMode(4, true);
    ram.write8(0xb8000 + 80 * 3 + 1, 0x1b);
    ram.write8(0xba000 + 80 * 3, 0xc0);
    for (int i = 0; i < 4; ++i) CHECK(vga.pixel(4 + i, 6) == i);
    CHECK(vga.pixel(0, 7) == 3 && vga.pixel(1, 7) == 0);

    // The ways to write to the planes
    vga.setMode(0x12, true);
    set(0x3c4, 2, 0x05); // Only planes 0 and 2
    bus.save(0xa0000, 1, 0x80);
    CHECK(vga.pixel(0, 0) == 5 && vga.pixel(1, 0) == 0);
    set(0x3c4, 2, 0x0f);
    bus.load(0xa0000, 1);
    set(0x3ce, 5, 1); // Mode 1 copies what was read
    bus.save(0xa0001, 1, 0);
    CHECK(vga.pixel(8, 0) == 5 && vga.pixel(9, 0) == 0);
    set(0x3ce, 5, 2); // Mode 2 has a color, and here a mask
    set(0x3ce, 8, 0x40);
    bus.load(0xa0001, 1);
    bus.save(0xa0001, 1, 9);
    CHECK(vga.pixel(8, 0) == 5 && vga.pixel(9, 0) == 9 && vga.pixel(10, 0) == 0);
    set(0x3ce, 5, 3); // Mode 3 has a mask, and a color in a register
    set(0x3ce, 8, 0xff);
    set(0x3ce, 0, 6);
    bus.load(0xa0001, 1);
    bus.save(0xa0001, 1, 0x20);
    CHECK(vga.pixel(9, 0) == 9 && vga.pixel(10, 0) == 6);
    set(0x3ce, 5, 0); // Mode 0 with a color, and exclusive or
    set(0x3ce, 1, 0x0f);
    set(0x3ce, 3, 0x18);
    bus.load(0xa0001, 1);
    bus.save(0xa0001, 1, 0);
    CHECK(vga.pixel(8, 0) == (5 ^ 6) && vga.pixel(10, 0) == 0);
    set(0x3ce, 3, 0);
    set(0x3ce, 1, 0);
    set(0x3ce, 4, 2); // Reads one plane, or compares colors
    CHECK((bus.load(0xa0000, 1) & 0xff) == 0x80);
    set(0x3ce, 5, 8);
    set(0x3ce, 2, 5);
    set(0x3ce, 7, 0x0f);
    CHECK((bus.load(0xa0000, 1) & 0xff) == 0x80);

    // Only what was changed is drawn again, also after writes without a call of the card
    vga.setMode(0x13, true);
    CHECK(vga.beginFrame() && vga.isRedrawn());
    CHECK(!vga.beginFrame());
    for (int i = 0; i < 2; ++i) {
        uint8_t *memory = bus.map(0xa0000 + 320 * 100, true);
        CHECK(memory);
        memory[7] = 42 + i;
        CHECK(vga.beginFrame() && !vga.isRedrawn() && vga.isLineChanged(100) && !vga.isLineChanged(50) && !vga.beginFrame());
        CHECK(vga.pixel(7, 100) == 42 + i);
    }
    bus.out(0x3c8, 43);
    for (int value : {63, 0, 21}) bus.out(0x3c9, value);
    bus.out(0x3c7, 43);
    for (int value : {63, 0, 21}) CHECK(bus.in(0x3c9) == value);
    CHECK(vga.beginFrame() && vga.isRedrawn());

    // Goes on after a break
    machine.save(ram.state());
    CHECK(ram.close(Machine::stateSize(), 1) && ram.open(1, true) && ram.resumed());
    machine.restore(ram.state());
    uint8_t color[3];
    vga.readPalette(43, color);
    CHECK(vga.width() == 320 && !vga.isText() && vga.pixel(7, 100) == 43 && color[0] == 63 && color[1] == 0 && color[2] == 21);
    CHECK(vga.beginFrame() && vga.isRedrawn());
    CHECK(vga.setMode(3, true) && vga.isText());
    CHECK(ram.close());
}

// Draws like a program that uses the BIOS
static void testVideoBios() {
    const uint8_t code[] = {0xb8, 0x12, 0x00, 0xcd, 0x10, 0xb8, 0x41, 0x0e, 0xbb, 0x0c, 0x00, 0xcd, 0x10, // Mode 12h, a red A
        0xb8, 0x09, 0x0c, 0xb9, 0x64, 0x00, 0xba, 0xc8, 0x00, 0xcd, 0x10, // A pixel at 100, 200
        0xb4, 0x0d, 0xcd, 0x10, 0x89, 0xc6, 0xb4, 0x0f, 0xcd, 0x10, 0xf4, 0xeb, 0xfd};
    startCode(code, sizeof(code));
    for (int i = 0; i < 20; ++i) run();
    Vga &vga = machine.vga();
    CHECK((machine.cpu().get(SI) & 0xff) == 9 && machine.cpu().get(AX) == 0x5012 && vga.pixel(100, 200) == 9 && vga.pixel(101, 200) == 0);
    int count = 0;
    for (int y = 0; y < 16; ++y) for (int x = 0; x < 16; ++x) {
        const int color = vga.pixel(x, y);
        CHECK(color == 0 || (color == 12 && x < 8));
        count += color != 0;
    }
    CHECK(count > 10 && count < 80);
    CHECK(ram.close());
}

static void testPicture() {
    const uint8_t code[] = {0xf4, 0xeb, 0xfd};
    startCode(code, sizeof(code));
    Vga &vga = machine.vga();
    Picture picture(vga);
    uint16_t colors[Picture::kWidth];
    const auto at = [&](int x, int y) { picture.compose(y, colors); return colors[x]; };
    // As large as the display, with a border above and below
    vga.setMode(0x13, true);
    vga.setPixel(0, 0, 15, false);
    vga.setPixel(319, 199, 15, false);
    picture.show(false, 240);
    CHECK(picture.begin() && !picture.canZoom() && at(0, 19) == 0 && at(0, 20) == 0xffff && at(319, 219) == 0xffff && at(319, 220) == 0);
    CHECK(!picture.begin());
    // Half as large: the average of four pixels
    vga.setMode(0x12, true);
    for (int i = 0; i < 4; ++i) vga.setPixel(200 + (i & 1), 100 + (i >> 1), 15, false);
    vga.setPixel(638, 478, 15, false);
    CHECK(picture.begin() && picture.canZoom() && at(100, 50) == 0xffff && at(101, 50) == 0 && at(100, 51) == 0);
    const uint16_t quarter = at(319, 239);
    CHECK((quarter & 31) == 7 && quarter >> 11 == 7);
    vga.beginFrame();
    vga.setPixel(0, 101, 1, false);
    CHECK(picture.begin() && picture.isLineChanged(50) && !picture.isLineChanged(200));
    // The real size around the middle, and then where the pointer is drawn
    picture.show(true, 240);
    CHECK(picture.begin() && picture.pointerX() == 320 && picture.pointerY() == 240);
    vga.setPixel(160, 120, 15, false);
    CHECK(picture.begin() && at(0, 0) == 0xffff);
    Bus &bus = (Bus &)machine;
    picture.moved(280, 200);
    bus.save(0xa0000 + 440 * 80 + 600 / 8, 1, 0xff);
    CHECK(picture.begin() && picture.pointerX() / 8 == 600 / 8 && picture.pointerY() == 440 && at(319, 239) == 0 && at(318, 238) == 0xffff);
    CHECK(ram.close());
}

// Gets the movement from the BIOS, like most drivers
static void testMouse() {
    uint8_t code[0x60] = {0xfb, 0x31, 0xc0, 0x8e, 0xc0, 0x8e, 0xd8, 0xbb, 0x40, 0x7c, 0xb8, 0x07, 0xc2, 0xcd, 0x15,
        0xb8, 0x05, 0xc2, 0xb7, 0x03, 0xcd, 0x15, 0xb8, 0x00, 0xc2, 0xb7, 0x01, 0xcd, 0x15, 0xf4, 0xeb, 0xfd};
    const uint8_t handler[] = {0x55, 0x89, 0xe5, 0x8b, 0x46, 0x0c, 0xa3, 0x00, 0x06, 0x8b, 0x46, 0x0a, 0xa3, 0x02, 0x06,
        0x8b, 0x46, 0x08, 0xa3, 0x04, 0x06, 0xff, 0x06, 0x06, 0x06, 0x5d, 0xcb};
    std::memcpy(code + 0x40, handler, sizeof(handler));
    startCode(code, sizeof(code));
    const auto wait = [] { for (int i = 0; i < 100; ++i) run(); };
    CHECK(!machine.usesMouse());
    wait();
    CHECK(machine.usesMouse() && ram.read16(0x606) == 0);
    machine.mouse(5, 3, 1);
    wait();
    CHECK(ram.read16(0x606) == 1 && ram.read8(0x600) == 0x29 && ram.read8(0x602) == 5 && ram.read8(0x604) == 0xfd);
    machine.mouse(-300, 0, 0); // More than one step
    wait();
    CHECK(ram.read16(0x606) >= 2 && (ram.read8(0x600) & 0x13) == 0x10);
    // Also with the ports
    Bus &bus = (Bus &)machine;
    bus.out(0x21, 0xff);
    const auto answer = [&] { for (int i = 0; i < 50 && !(bus.in(0x64) & 1); ++i) run(); CHECK((bus.in(0x64) & 0x21) == 0x21); return bus.in(0x60); };
    const auto send = [&](uint8_t value) { bus.out(0x64, 0xd4); bus.out(0x60, value); return answer(); };
    CHECK(send(0xff) == 0xfa && answer() == 0xaa && answer() == 0 && !machine.usesMouse());
    CHECK(send(0xf2) == 0xfa && answer() == 0 && send(0xf4) == 0xfa && machine.usesMouse());
    machine.mouse(0, -2, 2);
    CHECK(answer() == 0x0a && answer() == 0 && answer() == 2);
    CHECK(ram.close());
}

int main(int argc, char *argv[]) {
    if (argc < 2) {
        testBios();
        testDiskController();
        testGeometry();
        testKeys();
        testVga();
        testVideoBios();
        testPicture();
        testMouse();
        std::puts("BIOS of the PC passed");
        return 0;
    }
    FILE *file = std::fopen(argv[1], "rb");
    CHECK(file);
    uint8_t sector[512];
    while (std::fread(sector, 512, 1, file) == 1) disk.data.insert(disk.data.end(), sector, sector + 512);
    std::fclose(file);
    ram.setSpare(&flash);
    CHECK(ram.open(1, false) && machine.boot());
    ram.loads = ram.stores = 0;
    const double limit = argc > 2 ? std::atof(argv[2]) : 60;
    bool isDone = true;
    auto report = [&](const char *name) {
        std::printf("---- %.1f s, %.1f M instructions, %u pages loaded, %u read, %u stored and %u spared, %u reads and %u writes of the disk, about %.0f s for memory: %s\n%s", seconds,
            machine.cpu().executed / 1e6, ram.loads, ram.reads, ram.stores, ram.spared, disk.reads, disk.writes,
            ram.reads * 0.0008 + ram.stores * 0.0015 + ram.spared * 0.0025 + flash.erased * 0.15 + ram.loads * 0.00003, machine.problem() ? machine.problem() : name, screen().c_str());
    };
    for (int i = 3; i + 1 < argc && isDone; i += 2) {
        isDone = waitFor(argv[i], limit);
        report(isDone ? argv[i] : "not found");
        if (isDone) { type(argv[i + 1]); type("\n"); }
    }
    if (isDone) for (int i = 0; i < 6000; ++i) run();
    const Cpu::State state = machine.cpu().state();
    report("end");
    std::printf("cs %04x ip %x ds %04x ss %04x sp %x flags %x cr0 %x cr2 %x\n", state.segments[CS].selector, state.ip, state.segments[DS].selector,
        state.segments[SS].selector, state.registers[SP], state.flags, state.cr0, state.cr2);
    return isDone ? 0 : 1;
}
