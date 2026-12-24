// Checks the frame buffer, the menu and the Game Boy screen on a computer.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include <setjmp.h>
#include <string_view>

// The tests look at the inside of the screens
#define private public
#define protected public
#include "drivers/keyboard.h"
#include "engine/cardsave.h"
#include "engine/gamesave.h"
#include "engine/storage.h"
#include "engine/text.h"
#include "screens/aboutscreen.h"
#include "screens/gameboyscreen.h"
#include "screens/menuscreen.h"
#include "screens/registry.h"
#undef private
#undef protected

// Only the types of the emulator, with the same settings as in gameboyscreen.cpp
#define ENABLE_SOUND 0
#define ENABLE_LCD 1
#define WALNUT_GB_HEADER_ONLY
#include "walnut-cgb/walnut_cgb.h"

#include "gameflash.h"
#include "gbgames/colortest.h"
#include "gbgames/demo.h"

#define CHECK(condition) \
    do { if(!(condition)) { printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#define FRAME_MS 17
// Of a picture that was compared with the reference of cgb-acid2
#define COLOR_TEST_HASH 0x2a1a7944u

// Replaces engine/common.cpp
timetype getTime() { return 0; }
uint16_t getTimeDiffMS(timetype start) { return 0; }
static size_t freeMemory = 64 * 1024;
size_t getFreeMemory() { return freeMemory; }

// The card fails when a game saves, so the saves go to the flash. romlist_test.cpp
// runs games with a card that works.
CardSaveResult loadCardSave(const char *, uint8_t *, uint32_t, uint8_t *) { return CARD_SAVE_NONE; }
bool storeCardSave(const char *, const uint8_t *, uint32_t, const uint8_t *) { return false; }
bool keepOldCardSave(const char *) { abort(); }
StorageStatus openStorage() { return STORAGE_NO_CARD; }

// Replaces screens/registry.cpp
const ScreenInfo screenRegistry[] = {
    {SNAKESCREEN, "Snake", 0, NULL, 0, {}},
    {TETRISSCREEN, "Tetris", 3, NULL, 3, {"Easy", "Medium", "Hard"}},
};
const uint8_t screenCount = 2;

static Display display;
static int exits;
static void onReturn(int8_t, uint8_t) { exits++; }
static void onHighScore(uint32_t) {}

static int countPixels(Color color) {
    int count = 0;
    for (int y = 0; y < DISPLAY_HEIGHT; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++)
            count += display.getPixel(x, y).value == color.value;
    return count;
}

static void testFrameBuffer() {
    // An outline lies inside of its area, also at the edges of the screen
    const Rect2 areas[] = {Rect2(0, 0, 16, 16), Rect2(304, 224, 16, 16), Rect2(100, 50, 40, 10), Rect2(5, 5, 1, 1)};
    for (const Rect2 &area : areas) {
        display.clear(BLACKCOLOR);
        display.rect(area, WHITECOLOR);
        int right = area.x + area.w - 1, bottom = area.y + area.h - 1;
        for (int y = 0; y < DISPLAY_HEIGHT; y++)
            for (int x = 0; x < DISPLAY_WIDTH; x++) {
                bool inside = x >= area.x && x <= right && y >= area.y && y <= bottom;
                bool edge = x == area.x || x == right || y == area.y || y == bottom;
                CHECK(display.getPixel(x, y).value == (inside && edge ? 0xffff : 0));
            }
    }
    display.clear(BLACKCOLOR);
    display.rect(Rect2(5, 5, 0, 10), WHITECOLOR);
    CHECK(countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT);

    // Areas are cut off at each side of the screen
    struct { Rect2 area; int pixels; } cuts[] = {
        {Rect2(-10, 20, 30, 5), 20 * 5}, {Rect2(310, 20, 30, 5), 10 * 5}, {Rect2(20, -3, 5, 10), 5 * 7},
        {Rect2(20, 235, 50, 10), 50 * 5}, {Rect2(-20, 0, 20, 10), 0}, {Rect2(320, 0, 20, 10), 0},
        {Rect2(-5, -5, 400, 300), DISPLAY_WIDTH * DISPLAY_HEIGHT},
    };
    for (auto &cut : cuts)
        for (int alpha : {255, 128}) {
            display.clear(BLACKCOLOR);
            display.fillRect(cut.area, WHITECOLOR, alpha);
            CHECK(countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT - cut.pixels);
        }
    for (Vec2 pos : {Vec2(-1, 0), Vec2(320, 0), Vec2(0, -1), Vec2(0, 240)})
        display.setPixel(pos, WHITECOLOR);
}

static void testPicture() {
    // A picture of 144 lines fills the height, and the rest of the memory is free
    display.clear(REDCOLOR);
    size_t freeSize;
    uint8_t *memory = display.startPicture(144, &freeSize);
    CHECK((uintptr_t)memory % 8 == 0 && freeSize >= 102 * 1024);
    CHECK(countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT);
    memset(memory, 0xa5, freeSize);
    for (int line = 0; line < 144; line++)
        for (int column = 0; column < 160; column++)
            display.getLine(line)[column] = Color((uint16_t)((line + 1) << 8 | column));

    // Drawing is cut off at the edges of the corner
    display.fillRect(Rect2(-10, -10, 400, 300), REDCOLOR);
    display.fillRect(Rect2(-10, -10, 400, 300), WHITECOLOR, 128);
    display.clear(GREENCOLOR);
    for (int y = -5; y < DISPLAY_HEIGHT + 5; y++)
        for (int x = -5; x < DISPLAY_WIDTH + 5; x++)
            display.setPixel(Vec2(x, y), GREENCOLOR);
    drawText(&display, "WWWWWWWW", DISPLAY_WIDTH - 60, 14);
    drawText(&display, "WWWWWWWW", 200, -5);
    display.fillRect(Rect2(-10, -10, 400, 300), GREENCOLOR);
    for (size_t i = 0; i < freeSize; i++)
        CHECK(memory[i] == 0xa5);
    for (int y = 0; y < DISPLAY_HEIGHT; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            uint16_t expected = x < 13 || x >= 280 ? 0 : y * 144 / 240 + 1;
            // The first line that ends below the row
            if(expected != 0)
                for (expected = 1; expected * 240 / 144 <= y; expected++);
            // Five columns show three pixels, and the first one is two columns wide
            if(expected != 0)
                expected = expected << 8 | ((x - 13) * 3 + 1) / 5;
            if(x >= 280 && y < 24)
                expected = GREENCOLOR.value;
            CHECK(display.getPixel(x, y).value == expected);
        }
    display.endPicture();
    CHECK(countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT);

    // The icon next to the picture keeps its place
    drawText(&display, "USB", DISPLAY_WIDTH - 8, 6, Align::RIGHT);
    int textPixels = DISPLAY_WIDTH * DISPLAY_HEIGHT - countPixels(BLACKCOLOR);
    display.startPicture(144, &freeSize);
    drawText(&display, "USB", DISPLAY_WIDTH - 8, 6, Align::RIGHT);
    CHECK(textPixels > 0 && countPixels(BLACKCOLOR) == DISPLAY_WIDTH * DISPLAY_HEIGHT - textPixels);
    display.endPicture();
}

static void testMenu() {
    // The last option stays selected
    CHECK(MenuScreen(onReturn, onHighScore, 1, 3).currentOptionItem == 3);
    CHECK(MenuScreen(onReturn, onHighScore, 1, 0).currentOptionItem == 1);
    CHECK(MenuScreen(onReturn, onHighScore, 1, 9).currentOptionItem == 3);
    CHECK(MenuScreen(onReturn, onHighScore, 0, 1).currentOptionItem == 1);
}

static void testAbout() {
    AboutScreen about(onReturn, onHighScore, 0, 1);
    for (int i = 0; i < 2100; i++) {
        about.update(FRAME_MS);
        if(i % 20 == 0)
            about.draw(&display);
    }
    CHECK(about.scroll == 2100 * FRAME_MS / 33 % 1000);
}

static void run(GameBoyScreen &screen, int frames) {
    for (int i = 0; i < frames; i++) {
        screen.update(FRAME_MS);
        screen.draw(&display);
    }
}

static void testGameBoy() {
    exits = 0;
    {
        GameBoyScreen screen(onReturn, onHighScore, 1, matrixrain_gb, "/saves/Test.sav");
        run(screen, 600);
        CHECK(screen.errorText == NULL && display.hasPicture());
        CHECK(countPixels(BLACKCOLOR) < DISPLAY_WIDTH * DISPLAY_HEIGHT);

        // Whatever the battery icon left behind is removed
        display.fillRect(Rect2(280, 6, 40, 16), REDCOLOR);
        run(screen, 2);
        for (int y = 0; y < 24; y++)
            for (int x = 280; x < DISPLAY_WIDTH; x++)
                CHECK(display.getPixel(x, y).value != REDCOLOR.value);

        // Each key changes only its own button
        auto &joypad = screen.gb->direct.joypad_bits;
        uint8_t all = screen.gb->direct.joypad;
        screen.keyPressed(KEY_UP);
        CHECK(joypad.up == 0 && joypad.down == 1);
        screen.keyPressed(KEY_DOWN);
        screen.keyReleased(KEY_UP);
        CHECK(joypad.up == 1 && joypad.down == 0);
        screen.keyReleased(KEY_DOWN);
        for (uint8_t key = 0; key < KEY_COUNT; key++) {
            screen.keyPressed(key);
            CHECK((key == KEY_LEFT) == (joypad.left == 0) && (key == KEY_RIGHT) == (joypad.right == 0));
            CHECK((key == KEY_A) == (joypad.a == 0) && (key == KEY_B) == (joypad.b == 0));
            CHECK((key == KEY_START) == (joypad.start == 0) && (key == KEY_SELECT) == (joypad.select == 0));
            screen.keyReleased(key);
            CHECK(screen.gb->direct.joypad == all);
        }

        // Holding Select leaves the game, but pressing it does not
        for (int i = 0; i < 5; i++) {
            screen.keyPressed(KEY_SELECT);
            run(screen, 60);
            screen.keyReleased(KEY_SELECT);
            run(screen, 1);
        }
        CHECK(exits == 0);
        screen.keyPressed(KEY_SELECT);
        run(screen, 85);
        CHECK(exits == 0);
        run(screen, 10);
        CHECK(exits > 0);
    }
    CHECK(!display.hasPicture());

    // An error in a game shows a text, and Select goes back
    exits = 0;
    GameBoyScreen screen(onReturn, onHighScore, 1, matrixrain_gb, "/saves/Test.sav");
    run(screen, 10);
    std::vector<uint8_t> broken(32768, 0xd3); // Not an opcode
    screen.gb->rom = broken.data();
    gb_update_pages(screen.gb);
    run(screen, 10);
    CHECK(screen.errorText != NULL && screen.gb == NULL && !display.hasPicture());
    screen.keyPressed(KEY_A);
    screen.keyReleased(KEY_A);
    CHECK(exits == 0);
    screen.keyPressed(KEY_SELECT);
    CHECK(exits == 1);
}

static uint32_t hashDisplay() {
    uint32_t hash = 2166136261u;
    for (int y = 0; y < DISPLAY_HEIGHT; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++)
            hash = (hash ^ display.getPixel(x, y).value) * 16777619u;
    return hash;
}

// A copy of the game with another kind of save memory
static std::vector<uint8_t> makeCartridge(const uint8_t *game, uint8_t type, uint8_t saveCode, char name) {
    std::vector<uint8_t> rom(game, game + 32768);
    rom[0x134] = name;
    rom[0x147] = type;
    rom[0x149] = saveCode;
    rom[0x14d] = 0;
    for (int i = 0x134; i <= 0x14c; i++)
        rom[0x14d] -= rom[i] + 1;
    return rom;
}

static void testSaves() {
    memset(gameFlash, 0xff, sizeof(gameFlash));
    const uint8_t *game = colortest_gbc;
    std::vector<uint8_t> first = makeCartridge(game, 0x1b, 2, 'A'), second = makeCartridge(game, 0x1b, 3, 'B');
    std::vector<uint8_t> noBattery = makeCartridge(game, 0x1a, 2, 'C'), clock = makeCartridge(game, 0x10, 3, 'D');

    // Starts a game, checks a byte of its save memory, changes it and leaves
    auto play = [](std::vector<uint8_t> &rom, uint8_t expected, uint8_t value, int frames) {
        GameBoyScreen screen(onReturn, onHighScore, 1, colortest_gbc, "/saves/Test.sav");
        screen.rom = rom.data();
        run(screen, 1);
        CHECK(screen.errorText == NULL && screen.cartRam[0x1234] == expected);
        screen.gb->gb_cart_ram_write(screen.gb, 0x1234, value);
        run(screen, frames);
        CHECK(screen.errorText == NULL);
    };

    // Leaving saves at once, and each game has its own save
    play(first, 0, 11, 1);
    play(second, 0, 22, 1);
    play(first, 11, 12, 1);
    play(second, 22, 22, 1);
    play(noBattery, 0, 33, 200);
    play(noBattery, 0, 33, 1);

    {
        // The power can go off a second after the last change
        GameBoyScreen screen(onReturn, onHighScore, 1, colortest_gbc, "/saves/Test.sav");
        screen.rom = first.data();
        run(screen, 1);
        gameErases = 0;
        for (int i = 0; i < 20; i++) {
            screen.gb->gb_cart_ram_write(screen.gb, 0x1234, 50 + i);
            run(screen, 30);
        }
        CHECK(gameErases == 0);
        run(screen, 40);
        CHECK(gameErases > 0);
        uint8_t data[0x2000], none[GAME_CLOCK_SIZE];
        CHECK(loadGameSave(screen.gameId, data, sizeof(data), none) && data[0x1234] == 69);

        // Then there is nothing to save, also when the game writes the same again
        gameErases = 0;
        screen.gb->gb_cart_ram_write(screen.gb, 0x1234, 69);
        run(screen, 300);
        CHECK(gameErases == 0);

        // A game that never stops is saved now and then
        for (int i = 0; i < 3600; i++) {
            screen.gb->gb_cart_ram_write(screen.gb, 0x1234, i);
            run(screen, 1);
        }
        CHECK(gameErases > 0 && gameErases <= 4);

        // Changes of a game that crashes are not saved
        gameErases = 0;
        run(screen, 100);
        gameErases = 0;
        std::vector<uint8_t> broken(32768, 0xd3);
        screen.gb->gb_cart_ram_write(screen.gb, 0x1234, 99);
        screen.gb->rom = broken.data();
        gb_update_pages(screen.gb);
        run(screen, 100);
        CHECK(screen.errorText != NULL && gameErases == 0);
    }
    play(first, (uint8_t)3599, 0, 1);

    // The clock of a cartridge continues
    for (int i = 0; i < 3; i++) {
        GameBoyScreen screen(onReturn, onHighScore, 1, colortest_gbc, "/saves/Test.sav");
        screen.rom = clock.data();
        run(screen, 1);
        CHECK(screen.gb->rtc_real.reg.hour == 5 * i);
        screen.gb->rtc_real.reg.hour += 5;
    }
    memset(gameFlash, 0xff, sizeof(gameFlash));
}

static void testGameBoyColor(const char *folder) {
    {
        // cgb-acid2 draws a face that is only right if all parts of the picture are
        GameBoyScreen screen(onReturn, onHighScore, 1, colortest_gbc, "/saves/Test.sav");
        run(screen, 60);
        CHECK(screen.errorText == NULL && screen.gb->cgb.cgbMode);
        if(folder != NULL) {
            FILE *file = fopen((std::string(folder) + "/colortest.ppm").c_str(), "wb");
            CHECK(file != NULL);
            fprintf(file, "P6 %d %d 255\n", DISPLAY_WIDTH, DISPLAY_HEIGHT);
            for (int y = 0; y < DISPLAY_HEIGHT; y++)
                for (int x = 0; x < DISPLAY_WIDTH; x++) {
                    Color c = display.getPixel(x, y);
                    uint8_t rgb[] = {(uint8_t)(c.Colors.red << 3), (uint8_t)(c.Colors.green << 2), (uint8_t)(c.Colors.blue << 3)};
                    fwrite(rgb, 1, 3, file);
                }
            fclose(file);
        }
        if(hashDisplay() != COLOR_TEST_HASH)
            printf("Color test hash: 0x%08x\n", hashDisplay());
        CHECK(hashDisplay() == COLOR_TEST_HASH);

        // Sound registers are read with their own masks
        screen.gb->hram_io[0x11] = screen.gb->hram_io[0x3f] = 0;
        CHECK(__gb_read(screen.gb, 0xff11) == 0x3f && __gb_read(screen.gb, 0xff3f) == 0);
    }

    // Every change of a bank changes what the emulator reads and writes
    {
        GameBoyScreen screen(onReturn, onHighScore, 1, colortest_gbc, "/saves/Test.sav");
        std::vector<uint8_t> rom = makeCartridge(screen.rom, 0x1b, 3, 'E');
        rom.resize(8 * 0x4000);
        rom[0x148] = 2;
        rom[0x14d] -= 2 - screen.rom[0x148]; // Checksum of the header
        for (int bank = 1; bank < 8; bank++)
            rom[bank * 0x4000 + 0x3fff] = 0x40 + bank;
        screen.rom = rom.data();
        run(screen, 1);
        CHECK(screen.errorText == NULL);
        gb_s *gb = screen.gb;
        for (int bank = 1; bank < 8; bank++) {
            __gb_write(gb, 0xff70, bank);
            __gb_write(gb, 0xd123, 0x10 + bank);
            __gb_write(gb, 0xff4f, bank & 1);
            __gb_write(gb, 0x9123, 0x20 + (bank & 1));
        }
        for (int bank = 1; bank < 8; bank++) {
            __gb_write(gb, 0x2000, bank);
            CHECK(__gb_read(gb, 0x7fff) == 0x40 + bank);
            __gb_write(gb, 0xff70, bank);
            CHECK(__gb_read(gb, 0xd123) == 0x10 + bank && gb->wram[bank * 0x1000 + 0x123] == 0x10 + bank);
            __gb_write(gb, 0xff4f, bank & 1);
            CHECK(__gb_read(gb, 0x9123) == 0x20 + (bank & 1) && gb->vram[(bank & 1) * 0x2000 + 0x1123] == 0x20 + (bank & 1));
        }
        __gb_write(gb, 0xc456, 0x77);
        CHECK(__gb_read(gb, 0xe456) == 0x77);
    }

    // Clock registers that do not exist are not accessed
    {
        GameBoyScreen screen(onReturn, onHighScore, 1, colortest_gbc, "/saves/Test.sav");
        run(screen, 1);
        gb_s *gb = screen.gb;
        gb->mbc = 3;
        __gb_write(gb, 0x4000, 0x0c);
        __gb_write(gb, 0xa000, 0xff);
        CHECK(gb->rtc_real.bytes[4] == 0xc1);
        uint16_t pc = gb->cpu_reg.pc.reg;
        for (int bank = 0x0d; bank < 0x100; bank++) {
            __gb_write(gb, 0x4000, bank);
            __gb_write(gb, 0xa000, 0x55);
            CHECK(__gb_read(gb, 0xa000) == 0xff);
        }
        CHECK(gb->cpu_reg.pc.reg == pc && gb->rtc_real.bytes[4] == 0xc1);
    }

    // A game that waits for an interrupt that can not come can still be left
    for (uint8_t lcd : {0x00, 0x80}) {
        exits = 0;
        GameBoyScreen screen(onReturn, onHighScore, 1, colortest_gbc, "/saves/Test.sav");
        run(screen, 10);
        std::vector<uint8_t> halted(32768, 0x76);
        screen.gb->rom = halted.data();
        gb_update_pages(screen.gb);
        screen.gb->cpu_reg.pc.reg = 0x200;
        screen.gb->hram_io[0xff] = lcd ? 0x10 : 0; // Only the joypad, or nothing
        screen.gb->hram_io[0x0f] = 0;
        screen.gb->hram_io[0x40] = lcd;
        run(screen, 10);
        CHECK(screen.errorText == NULL && screen.gb->cpu_reg.pc.reg == 0x200);
        screen.keyPressed(KEY_SELECT);
        run(screen, 95);
        CHECK(exits > 0);
    }

    // A game uses the heap, the unused part of the frame buffer or both
    struct { int saveCode; size_t heap; bool fits; } layouts[] = {
        {0, 64, true}, {0, 20, true}, {0, 4, true}, {0, 1, false}, {2, 64, true}, {2, 4, true},
        {3, 64, true}, {3, 4, true}, {3, 1, false}, {5, 64, true}, {5, 20, true}, {5, 4, false}, {4, 64, false},
    };
    for (auto &layout : layouts) {
        GameBoyScreen screen(onReturn, onHighScore, 1, colortest_gbc, "/saves/Test.sav");
        std::vector<uint8_t> rom = makeCartridge(screen.rom, 0x1b, layout.saveCode, 'A');
        screen.rom = rom.data();
        freeMemory = layout.heap * 1024;
        run(screen, 1);
        CHECK((screen.errorText == NULL) == layout.fits && display.hasPicture() == layout.fits);
        if(!layout.fits)
            continue;

        // Its save memory is not shared with anything else
        const size_t sizes[] = {0, 0, 0x2000, 0x8000, 0x20000, 0x10000};
        CHECK((screen.cartRam != NULL) == (layout.saveCode != 0));
        if(screen.cartRam != NULL)
            memset(screen.cartRam, 0x5a, sizes[layout.saveCode]);
        run(screen, 60);
        CHECK(hashDisplay() == COLOR_TEST_HASH);
        for (size_t i = 0; i < sizes[layout.saveCode]; i++)
            CHECK(screen.cartRam[i] == 0x5a);
    }
    freeMemory = 64 * 1024;
    CHECK(!display.hasPicture());
}

// Usage: screens_test [folder for a screenshot]
int main(int argc, char **argv) {
    testFrameBuffer();
    testPicture();
    testMenu();
    testAbout();
    testGameBoy();
    testSaves();
    testGameBoyColor(argc > 1 ? argv[1] : NULL);
    printf("Screens passed\n");
    return 0;
}
