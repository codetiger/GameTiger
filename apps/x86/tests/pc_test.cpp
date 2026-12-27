// Starts a PC on this computer. Changes of its disk are not kept.
// Usage: pc_test image million-instructions [text to wait for, text to type]... [picture.ppm]
// Without an image, it runs small programs that use the BIOS.
#include "../src/ram.cpp"
#include "../src/guestmem.cpp"
#include "../src/display.cpp"
#include "../src/picture.cpp"
#include <map>
#include <array>
#include <string>
#include "check.h"
#include "memorycard.h"
extern "C" {
#include "tiny386/host.h"
#include "tiny386/pc.h"
}

namespace x86 { RamPager ram; }
using namespace x86;

// ---- The disk ----

static std::vector<uint8_t> disk;
static FILE *image = nullptr;
static uint32_t imageSectors = 0;
static std::map<uint32_t, std::array<uint8_t, 512>> changed;

extern "C" {
uint32_t host_disk_sectors() { return image ? imageSectors : disk.size() / 512; }
bool host_disk_read(uint32_t sector, uint8_t *data, uint32_t count) {
    if (sector + count > host_disk_sectors()) return false;
    if (!image) { std::memcpy(data, &disk[sector * 512], count * 512); return true; }
    fseeko(image, static_cast<off_t>(sector) * 512, SEEK_SET);
    if (std::fread(data, 512, count, image) != count) return false;
    for (uint32_t i = 0; i < count; ++i) {
        const auto found = changed.find(sector + i);
        if (found != changed.end()) std::memcpy(data + i * 512, found->second.data(), 512);
    }
    return true;
}
bool host_disk_write(uint32_t sector, const uint8_t *data, uint32_t count) {
    if (sector + count > host_disk_sectors()) return false;
    if (!image) std::memcpy(&disk[sector * 512], data, count * 512);
    else for (uint32_t i = 0; i < count; ++i) std::memcpy(changed[sector + i].data(), data + i * 512, 512);
    return true;
}
}

// ---- The PC ----

static PC *pc = nullptr;
static Display display;
static MemoryFlash flash;
static uint64_t executed = 0;

static void start(pc_drive drive) {
    CHECK(ram.open(1));
    guest_init();
    pc = pc_new(drive);
    display.attach(pc->vga);
}
static void run(uint32_t thousands) {
    while (thousands-- && pc->shutdown_state != 8 && ram.healthy()) {
        if (pc_idle(pc)) pc_wait(pc, 1000);
        pc_step(pc, 1000);
        executed += 1000;
    }
}
static std::string screen() {
    std::string text;
    if (!display.isText()) return text;
    for (int row = 0; row < display.rows(); ++row) {
        uint16_t cells[Display::kColumns];
        display.readRow(row, cells);
        std::string line;
        for (uint16_t cell : cells) line += (cell & 0xff) >= 32 && (cell & 0xff) < 127 ? static_cast<char>(cell) : (cell & 0xff) ? '#' : ' ';
        while (!line.empty() && line.back() == ' ') line.pop_back();
        text += line + "\n";
    }
    return text;
}
static bool waitFor(const std::string &text, uint32_t millions) {
    for (uint32_t i = 0; i < millions * 10; ++i) {
        if (screen().find(text) != std::string::npos) return true;
        run(100);
    }
    return false;
}
static void press(int code) {
    ps2_put_keycode(pc->kbd, 1, code);
    run(200);
    ps2_put_keycode(pc->kbd, 0, code);
    run(200);
}
static void type(const std::string &text) {
    static const char *const plain[] = {"1234567890-=", "qwertyuiop[]", "asdfghjkl;'`", "\\zxcvbnm,./"}, *const shifted[] = {"!@#$%^&*()_+", "QWERTYUIOP{}", "ASDFGHJKL:\"~", "|ZXCVBNM<>?"};
    static const int first[] = {2, 0x10, 0x1e, 0x2b};
    for (char character : text) {
        int code = character == '\n' ? 0x1c : character == ' ' ? 0x39 : 0;
        bool shift = false;
        for (int i = 0; i < 4 && !code; ++i) {
            if (const char *at = std::strchr(plain[i], character)) code = first[i] + (at - plain[i]);
            else if (const char *at = std::strchr(shifted[i], character)) { code = first[i] + (at - shifted[i]); shift = true; }
        }
        CHECK(code);
        if (shift) ps2_put_keycode(pc->kbd, 1, 0x2a);
        press(code);
        if (shift) ps2_put_keycode(pc->kbd, 0, 0x2a);
    }
}

// ---- Small programs ----

// A disk with a program in its first sector. All of them end with hlt, and go on in a loop.
static void startCode(const std::vector<uint8_t> &code) {
    disk.assign(4096 * 512, 0);
    CHECK(code.size() <= 446);
    std::memcpy(disk.data(), code.data(), code.size());
    const uint8_t entry[] = {0x80, 1, 1, 0, 6, 15, 63, 3, 63, 0, 0, 0, 0xc1, 0x0f, 0, 0};
    std::memcpy(&disk[446], entry, sizeof(entry));
    disk[510] = 0x55;
    disk[511] = 0xaa;
    start(PC_HARD_DISK);
}
static uint16_t word(uint32_t address) { return ram.read16(address); }

static void testBios() {
    // Writes a text, waits for a key and shows it, reads its own sector, and stops
    std::vector<uint8_t> code = {0xfb, 0xfc, 0x31, 0xc0, 0x8e, 0xd8, 0x8e, 0xc0, 0xbe, 0x40, 0x7c, 0xac, 0x84, 0xc0, 0x74, 0x06, 0xb4, 0x0e, 0xcd, 0x10, 0xeb, 0xf5, // print
        0xb4, 0x00, 0xcd, 0x16, 0xa3, 0x00, 0x06, 0xb4, 0x0e, 0xcd, 0x10, // key
        0xb8, 0x01, 0x02, 0xbb, 0x00, 0x90, 0xb9, 0x01, 0x00, 0xba, 0x80, 0x00, 0xcd, 0x13, // read
        0xf4, 0xeb, 0xfd};
    CHECK(code.size() <= 0x40);
    code.resize(0x40);
    for (char character : "Hello PC\r\n") code.push_back(character);
    startCode(code);
    CHECK(waitFor("Hello PC", 20));
    run(100);
    CHECK(word(0x9000 + 510) == 0);
    const Display::Cursor cursor = display.cursor();
    CHECK(cursor.visible && cursor.column == 0 && cursor.row > 0);

    // Goes on after a break, but not with another disk or version
    uint32_t size;
    void *state = pc_state(&size);
    CHECK(size <= RamPager::kStateSize && ram.close(state, size, 1));
    std::memset(state, 0, size);
    CHECK(ram.open(2, state, size) && !ram.resumed());
    start(PC_HARD_DISK);
    CHECK(waitFor("Hello PC", 20));
    state = pc_state(&size);
    CHECK(ram.close(state, size, 1));
    std::memset(state, 0, size);
    CHECK(ram.open(1, state, size) && ram.resumed());
    guest_init();
    pc = pc_get();
    display.attach(pc->vga);
    CHECK(screen().find("Hello PC") != std::string::npos);
    type("X");
    run(3000);
    CHECK(pc_idle(pc) && word(0x600) == 0x2d58 && word(0x9000 + 510) == 0xaa55 && screen().find("\nX\n") != std::string::npos);
    CHECK(ram.close());
}

// The program of a CD, which starts as a disk without emulation
static void testCd() {
    disk.assign(64 * 2048, 0);
    const auto sector = [](int number) { return &disk[number * 2048]; };
    std::memcpy(sector(16), "\1CD001\1", 7);
    std::memcpy(sector(17), "\0CD001\1EL TORITO SPECIFICATION", 30);
    sector(17)[0x47] = 19;
    std::memcpy(sector(18), "\xff" "CD001\1", 7);
    uint8_t *catalog = sector(19);
    catalog[0] = 1; catalog[28] = 0xaa; catalog[29] = 0x55; catalog[30] = 0x55; catalog[31] = 0xaa;
    catalog[32] = 0x88; catalog[38] = 4; catalog[40] = 20;
    const uint8_t code[] = {0xb8, 0x43, 0x0e, 0xcd, 0x10, 0xb0, 0x44, 0xcd, 0x10, 0xf4, 0xeb, 0xfd};
    std::memcpy(sector(20), code, sizeof(code));
    start(PC_CD);
    CHECK(waitFor("\nCD\n", 60));
    CHECK(ram.close());
}

static void testFloppy() {
    disk.assign(2880 * 512, 0);
    const uint8_t code[] = {0x88, 0xd0, 0x04, 0x41, 0xb4, 0x0e, 0xcd, 0x10, 0xb0, 0x3a, 0xcd, 0x10, 0xf4, 0xeb, 0xfd};
    std::memcpy(disk.data(), code, sizeof(code));
    disk[510] = 0x55;
    disk[511] = 0xaa;
    start(PC_FLOPPY);
    CHECK(waitFor("\nA:\n", 60));
    CHECK(ram.close());
}

// Sets a mode, and draws two pixels with the BIOS
static void startMode(uint8_t mode) {
    startCode({0xfb, 0xb4, 0x00, 0xb0, mode, 0xcd, 0x10, 0xb8, 0x01, 0x0c, 0x31, 0xdb, 0x31, 0xc9, 0x31, 0xd2, 0xcd, 0x10, // 1 at 0, 0
        0xb8, 0x03, 0x0c, 0xb9, 0x65, 0x00, 0xba, 0x33, 0x00, 0xcd, 0x10, 0xf4, 0xeb, 0xfd}); // 3 at 101, 51
    for (int i = 0; i < 300 && display.isText(); ++i) run(100);
    run(1000);
    CHECK(!display.isText() && pc_idle(pc));
}
static uint16_t pixel(int x, int y) {
    uint16_t colors[8];
    display.selectLine(y);
    display.readColors(x / 8, colors);
    return colors[x % 8];
}
static void testPictures() {
    const struct { uint8_t mode; int width, height; bool isTwoColors; } modes[] = {{4, 320, 200, false}, {6, 640, 200, true}, {0x0d, 320, 200, false}, {0x10, 640, 350, false}, {0x12, 640, 480, false}, {0x13, 320, 200, false}};
    for (const auto &mode : modes) {
        startMode(mode.mode);
        CHECK(display.width() == mode.width && display.height() == mode.height && display.beginFrame() && display.isRedrawn());
        const uint16_t back = pixel(50, 50), one = pixel(0, 0), three = pixel(101, 51);
        CHECK(back == 0 && one != 0 && three != 0 && (one != three || mode.isTwoColors));
        CHECK(pixel(1, 0) == 0 && pixel(100, 51) == 0 && pixel(102, 51) == 0 && pixel(101, 50) == 0 && pixel(101, 52) == 0);
        if (mode.mode == 0x13) CHECK(!(one & 0x1f) && one >> 11 > 20 && !(three & 0x1f)); // Blue, and cyan
        CHECK(!display.beginFrame());
        CHECK(ram.close());
    }

    // The last mode has all colors in its palette. Only what was changed is drawn again.
    startMode(0x13);
    Picture picture(display);
    uint16_t colors[Picture::kWidth];
    const auto at = [&](int x, int y) { picture.compose(y, colors); return colors[x]; };
    picture.show(false, 240);
    CHECK(picture.begin() && !picture.canZoom() && at(0, 19) == 0 && at(0, 20) == pixel(0, 0) && at(101, 71) == pixel(101, 51) && at(0, 220) == 0);
    CHECK(!picture.begin());
    CHECK(ram.close());

    // Half as large: the average of four pixels
    startMode(0x12);
    picture.show(false, 240);
    CHECK(picture.begin() && picture.canZoom() && at(50, 25) != 0 && at(51, 25) == 0 && at(50, 26) == 0);
    picture.show(true, 240);
    CHECK(picture.begin() && picture.pointerX() == 320 && picture.pointerY() == 240);
    CHECK(ram.close());
}

// 640 x 480 with many colors, as with the VESA drivers of larger systems
static void testVesa() {
    for (int bits : {8, 15, 16, 24, 32}) {
        const uint16_t mode = 0x4000 | (bits == 8 ? 0x101 : bits == 15 ? 0x110 : 0x111);
        startCode({0xb8, 0x02, 0x4f, 0xbb, static_cast<uint8_t>(mode), static_cast<uint8_t>(mode >> 8), 0xcd, 0x10, 0xa3, 0x00, 0x06, 0xf4, 0xeb, 0xfd});
        for (int i = 0; i < 300 && word(0x600) != 0x4f; ++i) run(100);
        CHECK(word(0x600) == 0x4f && !display.isText() && display.width() == 640 && display.height() == 480);
        // The BIOS has no modes with more, but drivers for this card can set them
        if (bits > 16) { pc->vga->vbe_regs[VBE_DISPI_INDEX_BPP] = bits; pc->vga->vbe_line_offset = 640 * bits / 8; }
        display.beginFrame();
        // Straight to the memory of the card
        const int bytes = (bits + 7) / 8, line = 300;
        const uint32_t address = GUEST_RAM_SIZE + display.lineAddress(line);
        const uint32_t red = bits == 8 ? 4 : bits == 15 ? 0x7c00 : bits == 16 ? 0xf800 : 0xff0000, blue = bits == 8 ? 1 : bits <= 16 ? 0x1f : 0xff;
        for (int x = 0; x < 640; ++x) for (int i = 0; i < bytes; ++i) *guest_write(address + x * bytes + i) = (x & 1 ? blue : red) >> i * 8;
        for (int x : {0, 1, 8, 341, 342, 638, 639}) {
            const uint16_t color = pixel(x, line);
            CHECK(x & 1 ? color >> 11 > 20 && !(color & 0x7ff) : (color & 31) > 20 && !(color >> 5));
        }
        CHECK(ram.close());
    }
}

// A program that waits for the packets of the mouse
static void testMouse() {
    startCode({0xf4, 0xeb, 0xfd});
    run(8000);
    CHECK(!ps2_mouse_enabled(pc->mouse));
    ps2_write_mouse(pc->mouse, 0xf4);
    CHECK(ps2_mouse_enabled(pc->mouse) && ps2_read_data(pc->mouse) == 0xfa);
    ps2_mouse_event(pc->mouse, 5, 3, 0, 1);
    CHECK(ps2_read_data(pc->mouse) == 0x29 && ps2_read_data(pc->mouse) == 5 && ps2_read_data(pc->mouse) == 0xfd);
    // Movement right after that comes soon, even if there is no more of it
    ps2_mouse_event(pc->mouse, 7, 0, 0, 1);
    ps2_mouse_poll(pc->mouse);
    CHECK(!ps2_mouse_waiting(pc->mouse));
    run(12000);
    ps2_mouse_poll(pc->mouse);
    CHECK(ps2_mouse_waiting(pc->mouse) && ps2_read_data(pc->mouse) == 9 && ps2_read_data(pc->mouse) == 7 && ps2_read_data(pc->mouse) == 0);
    run(12000);
    ps2_mouse_poll(pc->mouse);
    CHECK(!ps2_mouse_waiting(pc->mouse));
    CHECK(ram.close());
}

static uint8_t cmos(int index) {
    cmos_ioport_write(pc->cmos, 0x70, index);
    return cmos_ioport_read(pc->cmos, 0x71);
}
// Windows 95 needs less memory, and to find the disk in the CMOS, but later kinds must not find it
static void testWindows() {
    startCode({0xf4, 0xeb, 0xfd});
    CHECK(cmos(0x12) == 0 && (cmos(0x35) << 8 | cmos(0x34)) == (512 - 16) * 16);
    CHECK(ram.close());
    std::memcpy(&disk[63 * 512 + 3], "MSWIN4.1", 8);
    start(PC_HARD_DISK);
    CHECK(cmos(0x12) == 0xf0 && cmos(0x19) == 47 && cmos(0x23) == 63 && (cmos(0x35) << 8 | cmos(0x34)) == (64 - 16) * 16);
    CHECK(ram.close());
}
// Some images have a few bytes after the last sector
static void testFloppySize() {
    for (const int more : {0, 2}) {
        disk.assign((2880 + more) * 512, 0);
        const uint8_t code[] = {0xb8, 0x46, 0x0e, 0xcd, 0x10, 0xf4, 0xeb, 0xfd}; // F
        std::memcpy(disk.data(), code, sizeof(code));
        disk[510] = 0x55;
        disk[511] = 0xaa;
        start(PC_FLOPPY);
        CHECK(waitFor("Booting from Floppy...\nF", 60));
        CHECK(ram.close());
    }
}

static void savePicture(const char *path) {
    static uint16_t pixels[Picture::kHeight][Picture::kWidth];
    Picture picture(display);
    display.redraw();
    picture.show(false, Picture::kHeight);
    picture.begin();
    for (int y = 0; y < Picture::kHeight; ++y) picture.compose(y, pixels[y]);
    FILE *file = std::fopen(path, "wb");
    CHECK(file);
    std::fprintf(file, "P6 320 240 255\n");
    for (auto &row : pixels) for (uint16_t color : row) {
        const uint8_t parts[] = {uint8_t((color & 31) << 3), uint8_t((color >> 5 & 63) << 2), uint8_t(color >> 11 << 3)};
        std::fwrite(parts, 1, 3, file);
    }
    std::fclose(file);
}

int main(int argc, char **argv) {
    cardFile.reserve(520u << 20);
    if (argc < 3) {
        testBios();
        testCd();
        testFloppySize();
        testPictures();
        testVesa();
        testMouse();
        testWindows();
        testFloppy();
        std::puts("PC passed");
        return 0;
    }
    image = std::fopen(argv[1], "rb");
    CHECK(image);
    fseeko(image, 0, SEEK_END);
    imageSectors = ftello(image) / 512;
    char name[5] = {};
    fseeko(image, 0x8001, SEEK_SET);
    const bool isCd = std::fread(name, 1, 5, image) == 5 && std::memcmp(name, "CD001", 5) == 0;
    ram.setSpare(&flash);
    start(isCd ? PC_CD : imageSectors <= 5760 ? PC_FLOPPY : PC_HARD_DISK);
    const uint32_t millions = std::atoi(argv[2]);
    bool isDone = true;
    int i = 3;
    const auto report = [&](const char *text) {
        std::printf("---- %s: %.0f million instructions, %.0f s for the PC, pages: %u read, %u stored and %u spared\n%s", text, executed / 1e6, pc_nanoseconds() / 1e9, ram.reads, ram.stores, ram.spared, screen().c_str());
    };
    for (; i + 1 < argc && isDone; i += 2) {
        isDone = waitFor(argv[i], millions);
        report(isDone ? argv[i] : "not found");
        if (isDone) type(argv[i + 1]);
    }
    if (isDone) run(millions * 1000);
    report("end");
    if (i < argc) savePicture(argv[i]);
    return isDone && ram.healthy() ? 0 : 1;
}
