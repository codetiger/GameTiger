// Runs small NES programs on a computer. Real test programs, such as nestest and the
// ones of blargg, were also used while writing the emulator, but have no clear licenses.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <memory>
#include <vector>

#include "nes/nes.h"
#include "nesrom.h"

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

struct Console {
    std::vector<uint8_t> file, prgRam, chrRam;
    std::unique_ptr<Nes> nes = std::make_unique<Nes>();
    uint16_t picture[NES_HEIGHT][NES_WIDTH];
    std::vector<int16_t> sound;

    static uint16_t *getLine(void *user, int line) {
        CHECK(line >= 0 && line < NES_HEIGHT);
        return ((Console*)user)->picture[line];
    }
    static void playSound(void *user, const int16_t *samples, int count) {
        std::vector<int16_t> &sound = ((Console*)user)->sound;
        sound.insert(sound.end(), samples, samples + count);
    }
    Console(const NesRom &rom) : file(rom.file) {
        NesInfo info;
        CHECK(nesReadHeader(this->file.data(), info) && nesIsSupported(info) && info.getFileSize() == this->file.size());
        this->prgRam.resize(info.prgRamSize);
        this->chrRam.resize(info.chrRamSize);
        this->nes->user = this;
        this->nes->getLine = getLine;
        this->nes->playSound = playSound;
        this->nes->soundStep = (int)(NES_FRAME_CYCLES * NES_CYCLE / 360);
        nesStart(*this->nes, this->file.data(), info, this->prgRam.data(), this->chrRam.data());
    }
    void run(int frames) {
        for (int i = 0; i < frames; i++)
            nesRunFrame(*this->nes);
        CHECK(!this->nes->isJammed);
    }
    uint8_t ram(int address) { return this->nes->ram[address]; }
};

static void testHeader() {
    NesInfo info;
    NesRom rom(4, 2, 3, 3);
    CHECK(nesReadHeader(rom.file.data(), info) && nesIsSupported(info));
    CHECK(info.mapper == 4 && info.prgSize == 0x8000 && info.chrSize == 0x6000 && info.chrRamSize == 0 && info.hasBattery && info.isVertical);
    CHECK(info.getFileSize() == rom.file.size());
    // A text of an old tool in the unused part does not change the type
    memcpy(&rom.file[7], "DiskDude!", 9);
    CHECK(nesReadHeader(rom.file.data(), info) && info.mapper == 4);
    // Newer files, with larger numbers
    NesRom large(1, 1, 0);
    const uint8_t end[9] = {0x08, 0, 0x01, 0x90, 0, 0, 0, 0, 0};
    memcpy(&large.file[7], end, sizeof(end));
    CHECK(nesReadHeader(large.file.data(), info) && info.prgSize == 257 * 0x4000 && info.prgRamSize == 0x8000 && info.chrRamSize == 0x2000);
    large.file[8] = 1; // Type 257
    CHECK(nesReadHeader(large.file.data(), info) && !nesIsSupported(info));
    large.file[9] = 0x0f;
    CHECK(!nesReadHeader(large.file.data(), info));
    rom.file[7] = 0x50;
    rom.file[12] = 0;
    memset(&rom.file[8], 0, 8);
    CHECK(nesReadHeader(rom.file.data(), info) && info.mapper == 0x54 && !nesIsSupported(info));
    rom.file[4] = 0;
    CHECK(!nesReadHeader(rom.file.data(), info));
    rom.file[0] = 'X';
    CHECK(!nesReadHeader(rom.file.data(), info));
}

// Compares results and flags with a simple description of each operation
static void testProcessor() {
    struct { uint8_t code; int (*result)(int a, int m, int c); int (*carry)(int a, int m, int c); int (*overflow)(int a, int m, int c); } operations[] = {
        {0x69, [](int a, int m, int c) { return a + m + c; }, [](int a, int m, int c) { return (int)(a + m + c > 255); },
            [](int a, int m, int c) { int sum = (int8_t)a + (int8_t)m + c; return (int)(sum < -128 || sum > 127); }},
        {0xe9, [](int a, int m, int c) { return a - m - !c; }, [](int a, int m, int c) { return (int)(a - m - !c >= 0); },
            [](int a, int m, int c) { int sum = (int8_t)a - (int8_t)m - !c; return (int)(sum < -128 || sum > 127); }},
        {0x29, [](int a, int m, int) { return a & m; }, NULL, NULL},
        {0x09, [](int a, int m, int) { return a | m; }, NULL, NULL},
        {0x49, [](int a, int m, int) { return a ^ m; }, NULL, NULL},
        {0xa9, [](int, int m, int) { return m; }, NULL, NULL},
        {0x0a, [](int a, int, int) { return a << 1; }, [](int a, int, int) { return a >> 7; }, NULL},
        {0x2a, [](int a, int, int c) { return a << 1 | c; }, [](int a, int, int) { return a >> 7; }, NULL},
        {0x4a, [](int a, int, int) { return a >> 1; }, [](int a, int, int) { return a & 1; }, NULL},
        {0x6a, [](int a, int, int c) { return a >> 1 | c << 7; }, [](int a, int, int) { return a & 1; }, NULL},
    };
    for (auto &operation : operations)
        for (int round = 0; round < 40; round++) {
            const int a = round < 4 ? round / 2 * 0x80 : rand() & 255, m = round < 4 ? round % 2 * 0x80 : rand() & 255, c = round & 1;
            NesRom rom;
            rom.code({0xa2, 0xff, 0x9a, 0xb8, c ? 0x38 : 0x18, 0xa9, a, operation.code});
            if((operation.code & 15) == 9)
                rom.code({m});
            rom.code({0x08, 0x85, 0x10, 0x68, 0x85, 0x11}).stay();
            Console console(rom);
            console.run(1);
            const int result = operation.result(a, m, c) & 255;
            const int carry = operation.carry != NULL ? operation.carry(a, m, c) : c;
            const int overflow = operation.overflow != NULL ? operation.overflow(a, m, c) : 0;
            CHECK(console.ram(0x10) == result);
            CHECK(console.ram(0x11) == (0x34 | carry | overflow << 6 | (result == 0) << 1 | (result & 0x80)));
        }

    // Addresses wrap around inside of their page, and code can run from the memory
    NesRom rom;
    rom.code({0xa9, 0x34, 0x85, 0xff, 0xa9, 0x02, 0x85, 0x00}); // The address 0x0234 at 0xff and 0x00
    rom.code({0xa2, 0x0f, 0xa9, 0x77, 0x81, 0xf0}); // Stores to it with X = 0x0f
    rom.code({0xa9, 0xe6, 0x8d, 0x00, 0x03, 0xa9, 0x20, 0x8d, 0x01, 0x03, 0xa9, 0x60, 0x8d, 0x02, 0x03, 0x20, 0x00, 0x03}); // inc 0x20, rts
    rom.code({0x18, 0xa9, 0x01, 0x85, 0x30, 0xa0, 0x05, 0x88, 0xd0, 0xfd, 0x84, 0x31, 0x07, 0x30}).stay(); // The last one is not documented
    Console console(rom);
    console.run(1);
    CHECK(console.ram(0x234) == 0x77 && console.ram(0x20) == 1 && console.ram(0x31) == 0 && console.ram(0x30) == 2);
    CHECK(console.nes->a == (0x01 | 0x02) && console.nes->sp == 0xfd);

    // Code that stops the processor
    NesRom broken;
    broken.code({0x02});
    Console stopped(broken);
    nesRunFrame(*stopped.nes);
    CHECK(stopped.nes->isJammed);
}

// A frame has the right length, and causes one interrupt
static void testTime() {
    NesRom rom;
    rom.position = rom.start() + 0x3e00; // 0xfe00
    rom.code({0xe6, 0x40, 0xd0, 0x02, 0xe6, 0x41, 0x40}); // Counts at 0x40
    rom.setVector(0xfffa, 0xfe00);
    rom.position = rom.start();
    rom.waitFor(0x80).store(0x2000, 0x80).stay();
    Console console(rom);
    console.run(301);
    CHECK((console.ram(0x40) | console.ram(0x41) << 8) == 300);
    CHECK(abs((int)console.sound.size() - 301 * 360) < 10);
}

static uint16_t color(int red, int green, int blue) { return red >> 3 | green >> 2 << 5 | blue >> 3 << 11; }

// Sets colors 0 to 3 of the background and the sprites, and tiles 1 (left half in color
// 1) and 2 (all in color 3)
static NesRom makePicture(int mapper = 0, int prgUnits = 1, int chrUnits = 1, uint8_t flags = 0) {
    NesRom rom(mapper, prgUnits, chrUnits, flags);
    for (int bank = 0; bank < chrUnits; bank++) {
        memset(rom.chr() + bank * 0x2000 + 16, 0xf0, 8);
        memset(rom.chr() + bank * 0x2000 + 32, 0xff, 16);
    }
    rom.code({0x78}).waitFor(0x80).waitFor(0x80).setPicture(0x3f00);
    for (int value : {0x0f, 0x20, 0x16, 0x2a})
        rom.store(0x2007, value);
    rom.setPicture(0x3f10);
    for (int value : {0x0f, 0x12, 0x20, 0x16})
        rom.store(0x2007, value);
    return rom;
}

static void testPicture() {
    const uint16_t black = 0, white = 0xffff, red = color(0xc7, 0x2e, 0), blue = color(0x4b, 0x30, 0xff);
    NesRom rom = makePicture();
    rom.setPicture(0x2000).store(0x2007, 1).store(0x2007, 2);
    // Sprite 0 in front of the second tile, sprite 1 below it at the same place, sprite 2
    // behind the background at the first tile
    rom.store(0x2003, 0);
    const int sprites[] = {1, 2, 0x00, 8, 1, 1, 0x40, 12, 255, 0, 0, 0};
    for (int value : sprites)
        rom.store(0x2004, value);
    rom.store(0x2003, 12);
    for (int value : {8, 2, 0x20, 4})
        rom.store(0x2004, value);
    rom.setPicture(0x2020).store(0x2007, 1);
    rom.store(0x2005, 0).store(0x2005, 0).store(0x2000, 0).store(0x2001, 0x1e);
    rom.waitFor(0x40).code({0xe6, 0x50}).stay();
    Console console(rom);
    console.run(6);
    auto &picture = console.picture;
    // The first two tiles
    CHECK(picture[0][0] == white && picture[0][3] == white && picture[0][4] == black && picture[0][7] == black && picture[0][8] != black && picture[0][16] == black);
    const uint16_t tileGreen = picture[0][8];
    CHECK(tileGreen == color(0x43, 0xf6, 0x11) || tileGreen == color(0x7a, 0xe7, 0x00));
    CHECK(picture[1][8] == tileGreen);
    // Sprites start one line below their position, and the first one wins
    CHECK(picture[2][8] == red && picture[2][15] == red && picture[9][8] == red && picture[10][12] == black);
    CHECK(picture[2][16] == blue && picture[2][19] == blue && picture[2][20] == black);
    // The one behind the background only shows where that is empty
    CHECK(picture[9][3] == white && picture[9][4] == red && picture[8][4] == black);
    CHECK(console.ram(0x50) == 1);

    // Scrolling moves the second page in from the right, by single pixels
    for (int scroll : {0, 3, 8, 13, 255}) {
        NesRom moved = makePicture(0, 1, 1, 1); // Two pages next to each other
        moved.setPicture(0x2000).store(0x2007, 2).setPicture(0x241f).store(0x2007, 2);
        moved.store(0x2005, scroll).store(0x2005, 0).store(0x2000, 0).store(0x2001, 0x0a).stay();
        Console other(moved);
        other.run(6);
        for (int x = 0; x < NES_WIDTH; x++) {
            const int from = x + scroll;
            const bool isTile = from < 8 || (from >= 256 + 248 && from < 512);
            CHECK(other.picture[4][x] == (isTile ? tileGreen : black));
        }
        // The left column can be hidden
        other.nes->mask = 0x08;
        other.run(1);
        CHECK(other.picture[4][0] == black);
    }
    for (int scroll : {0, 5, 100, 239}) {
        NesRom moved = makePicture(0, 1, 1, 0); // Below each other
        moved.setPicture(0x2000).store(0x2007, 2).setPicture(0x2800).store(0x2007, 2);
        moved.store(0x2005, 0).store(0x2005, scroll).store(0x2000, 0).store(0x2001, 0x0a).stay();
        Console other(moved);
        other.run(6);
        for (int y = 0; y < NES_HEIGHT; y++) {
            const int from = (y + scroll) % NES_HEIGHT;
            CHECK(other.picture[y][2] == (from < 8 ? tileGreen : black));
        }
    }
}

// The line counter of MMC3 splits the picture, and all banks can be reached
static void testCartridges() {
    NesRom split = makePicture(4, 2, 1);
    split.position = split.start() + 0x3e00;
    split.store(0xe000, 0).store(0x2001, 0x00).code({0xe6, 0x60, 0x40});
    split.setVector(0xfffe, 0xfe00);
    split.position = split.start() + 0x200;
    const int loop = split.address();
    split.waitFor(0x80).store(0xc000, 99).store(0xc001, 0).store(0xe001, 0).store(0x2005, 0).store(0x2005, 0).store(0x2000, 0x08).store(0x2001, 0x1e);
    split.code({0x58, 0x4c, loop & 0xff, loop >> 8});
    split.position = split.start() + 0x100;
    // Fills the page with tile 2
    split.setPicture(0x2000).code({0xa2, 0x04, 0xa0, 0x00, 0xa9, 0x02, 0x8d, 0x07, 0x20, 0x88, 0xd0, 0xfa, 0xca, 0xd0, 0xf7, 0x4c, loop & 0xff, loop >> 8});
    // The first part ends with a jump to the second one
    int end = 0;
    for (int i = 0; i < 0x100; i++)
        if(split.at(0xc000 + i) != 0)
            end = i + 1;
    split.at(0xc000 + end) = 0x4c;
    split.at(0xc000 + end + 1) = 0x00;
    split.at(0xc000 + end + 2) = 0xc1;
    Console console(split);
    console.run(8);
    CHECK(console.ram(0x60) >= 3 && console.picture[50][100] != 0 && console.picture[98][100] != 0 && console.picture[100][100] == 0);

    // Reads the number of each bank of 8 KB at 0x8000
    for (int mapper : {1, 2, 4, 7, 11, 28, 34, 66, 71, 206}) {
        const int count = mapper == 66 ? 8 : 16;
        NesRom rom(mapper, count, 0);
        for (int bank = 0; bank < count; bank++)
            memset(&rom.file[16 + bank * 0x4000 + 0x100], bank + 1, 16);
        // Every 32 KB have the same code, as some types replace all of it
        rom.code({0x4c, 0x00, 0x02}); // jmp 0x0200
        for (int i = 0; i < 0x4000; i++)
            for (int bank = 0; bank < count - 1; bank++)
                if(i < 0x100 || i >= 0x200)
                    rom.file[16 + bank * 0x4000 + i] = rom.at(0xc000 + i);
        Console other(rom);
        // The code in the memory selects a bank, and stores what it finds
        Nes &nes = *other.nes;
        auto write = [&](int address, int value) {
            const uint8_t code[] = {0xa9, (uint8_t)value, 0x8d, (uint8_t)address, (uint8_t)(address >> 8), 0x4c, 0x05, 0x02};
            memcpy(nes.ram + 0x200, code, sizeof(code));
            nes.pc = 0x200;
            nes.flags = 0x04;
            other.run(1);
        };
        auto writeMmc1 = [&](int address, int value) {
            for (int i = 0; i < 5; i++)
                write(address, value >> i & 1);
        };
        for (int bank = 0; bank < count; bank++) {
            int expected = bank;
            switch(mapper) {
                case 1: writeMmc1(0xe000, bank); break;
                case 4:
                case 206: write(0x8000, 6); write(0x8001, bank * 2); break;
                case 28: write(0x5000, 0x80); write(0x8000, 0x3c); write(0x5000, 0x01); write(0x8000, bank); expected = 14; break;
                case 7:
                case 11:
                case 34: write(0x8000, bank / 2); expected = bank & ~1; break;
                case 66: write(0x8000, bank / 2 << 4); expected = bank & ~1; break;
                default: write(0xc000, bank);
            }
            const uint8_t read[] = {0xad, 0x05, 0x81, 0x85, 0x70, 0x4c, 0x05, 0x02};
            memcpy(nes.ram + 0x200, read, sizeof(read));
            nes.pc = 0x200;
            other.run(1);
            if(mapper != 28)
                CHECK(nes.ram[0x70] == expected + 1);
            else
                CHECK(nes.ram[0x70] >= 1 && nes.ram[0x70] <= count);
        }
    }
}

// A pulse of 440 Hz has that pitch, and is silent after it was switched off
static void testSound() {
    NesRom rom;
    rom.store(0x4015, 1).store(0x4000, 0xbf).store(0x4001, 0).store(0x4002, 0xfd).store(0x4003, 0).stay();
    Console console(rom);
    console.run(180);
    std::vector<int16_t> &sound = console.sound;
    int rises = 0, loudest = 0;
    const size_t start = 120 * 360;
    for (size_t i = start; i < sound.size(); i++) {
        rises += sound[i - 1] < 0 && sound[i] >= 0;
        loudest = std::max(loudest, abs(sound[i]));
    }
    CHECK(abs(rises - 440) <= 8 && loudest > 2000 && loudest < 16000);
    console.nes->soundEnabled = 0;
    console.nes->pulses[0].length = 0;
    console.run(120);
    for (size_t i = sound.size() - 360; i < sound.size(); i++)
        CHECK(abs(sound[i]) < 60);

    // All channels at once, with samples and their interrupt
    NesRom all;
    all.position = all.start() + 0x3e00;
    all.code({0xe6, 0x40, 0x2c, 0x15, 0x40}).store(0x4015, 0x1f).code({0x40});
    all.setVector(0xfffe, 0xfe00);
    all.position = all.start();
    for (int i = 0; i < 0x100; i++)
        all.at(0xd000 + i) = i % 32 < 16 ? 0xff : 0;
    all.store(0x4015, 0x0f);
    for (int address : {0x4000, 0x4004, 0x400c})
        all.store(address, 0xbf).store(address + 2, address & 0xc ? 0x80 : 0x02).store(address + 3, 0xf9);
    all.store(0x4008, 0xff).store(0x400a, 0xff).store(0x400b, 0xf8).store(0x4010, 0x8f).store(0x4012, 0x40).store(0x4013, 0x0f).store(0x4015, 0x1f).code({0x58}).stay();
    Console loud(all);
    loud.run(60);
    // 241 bytes of 8 bits, with 54 cycles each
    const int expected = 60 * 29780 / (241 * 8 * 54);
    CHECK(abs(loud.ram(0x40) - expected) <= 2);
    CHECK((int)loud.sound.size() > 59 * 360);
}

static void testController() {
    NesRom rom;
    rom.code({0x78});
    const int loop = rom.address();
    rom.store(0x4016, 1).store(0x4016, 0).code({0xa2, 0x08, 0xad, 0x16, 0x40, 0x4a, 0x26, 0x10, 0xca, 0xd0, 0xf7, 0xa5, 0x10, 0x85, 0x11, 0x4c, loop & 0xff, loop >> 8});
    Console console(rom);
    console.nes->buttons = NES_A | NES_START | NES_RIGHT;
    console.run(2);
    CHECK(console.ram(0x11) == 0x91); // The first one is in the highest bit
}

// Nothing that a broken file does may reach memory outside of the emulator
static void testBroken() {
    for (int round = 0; round < 260; round++) {
        static const int mappers[] = {0, 1, 2, 3, 4, 7, 11, 28, 34, 66, 71, 206};
        const int mapper = mappers[round % 12];
        NesRom rom(mapper, 1 + rand() % 5, rand() % 4, rand() & 11);
        for (size_t i = 16; i < rom.file.size(); i++)
            rom.file[i] = rand() >> 7;
        // Without the codes that stop the processor, as nothing would happen after them
        for (size_t i = 16; i < rom.file.size(); i++)
            if((rom.file[i] & 0x1f) == 0x12 || (rom.file[i] & 0x9f) == 0x02)
                rom.file[i] = round % 3 ? 0x8d : 0xea;
        if(round % 4 == 1) // Runs into the end of the memory
            for (int i = 0xf000; i < 0xfffa; i++)
                rom.at(i) = 0xea;
        rom.setVector(0xfffc, round % 5 == 2 ? rand() & 0x7fff : 0x8000 | rand());
        Console console(rom);
        for (uint8_t &value : console.nes->ram)
            value = rand() >> 7;
        for (int i = 0; i < 12; i++) {
            console.nes->mask = rand();
            nesRunFrame(*console.nes);
            if(console.nes->isJammed)
                nesReset(*console.nes);
        }
    }
}

int main() {
    srand(1);
    testHeader();
    testProcessor();
    testTime();
    testPicture();
    testCartridges();
    testSound();
    testController();
    testBroken();
    printf("NES passed\n");
}
