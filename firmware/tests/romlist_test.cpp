// Runs the list of games on the microSD card on a computer, with a simulated card
// and flash. Includes the source files it needs, as the emulator is slow to compile.

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

// The test looks at the inside of the screens
#define private public
#define protected public
#include "../src/engine/assets.cpp"
#include "../src/engine/framebuffer.cpp"
#include "../src/engine/gamesave.cpp"
#undef HEADER_MAGIC
#include "../src/engine/image.cpp"
#include "../src/engine/romstore.cpp"
#include "../src/engine/sound.cpp"
#include "../src/engine/text.cpp"
#include "../src/engine/tilemap.cpp"
#include "../src/screens/gameboyscreen.cpp"
#include "../src/screens/romlistscreen.cpp"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#include "gameflash.h"
#include "simcard.h"

// Replaces engine/common.cpp
timetype getTime() { return 0; }
uint16_t getTimeDiffMS(timetype start) { return 0; }
size_t getFreeMemory() { return 64 * 1024; }

#define CARD_SECTORS (64 * 2048)
#define TIGER "/roms/Tiger's Quest - \xc3\x89t\xc3\xa9 (USA, Europe) (Rev 1).gbc"

static Display display;
static int exits;
static std::string folder;

static void onReturn(int8_t, uint8_t option) {
    CHECK(option == 1);
    exits++;
}

static void writeFile(const char *path, const std::vector<uint8_t> &data) {
    FIL file;
    UINT size;
    CHECK(f_open(&file, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
    CHECK(f_write(&file, data.data(), data.size(), &size) == FR_OK && size == data.size());
    CHECK(f_close(&file) == FR_OK);
}

// A game of the given size that runs, as it starts with a small real one
static std::vector<uint8_t> makeRom(int sizeCode, uint8_t type, uint8_t name) {
    std::vector<uint8_t> rom(0x8000 << sizeCode);
    for (size_t i = 0; i < rom.size(); i++)
        rom[i] = (i * 2654435761u + name) >> 24;
    memcpy(rom.data(), matrixrain_gb, 0x8000);
    rom[ROM_TITLE] = name;
    rom[ROM_CARTRIDGE_TYPE] = type;
    rom[ROM_SIZE_CODE] = sizeCode;
    rom[0x149] = type == 0x1b ? 2 : 0;
    rom[ROM_CHECKSUM] = 0;
    for (int i = ROM_TITLE; i < ROM_CHECKSUM; i++)
        rom[ROM_CHECKSUM] -= rom[i] + 1;
    return rom;
}

static void formatCard() {
    static uint8_t work[4096];
    MKFS_PARM format = {FM_FAT | FM_FAT32, 0, 0, 0, 0};
    card.insert(CARD_LARGE, CARD_SECTORS);
    CHECK(openStorage() == STORAGE_UNKNOWN_FORMAT);
    CHECK(f_mkfs("", &format, work, sizeof(work)) == FR_OK && openStorage() == STORAGE_READY);
}

static void show(RomListScreen &screen, const char *name) {
    screen.draw(&display);
    if(!folder.empty())
        display.save((folder + "/romlist-" + name + ".ppm").c_str());
}

static bool shows(RomListScreen &screen, const char *message) {
    screen.draw(&display);
    return screen.state == RomListScreen::MESSAGE && strcmp(screen.message, message) == 0;
}

static void press(RomListScreen &screen, uint8_t key) {
    screen.keyPressed(key);
    screen.keyReleased(key);
    screen.draw(&display);
}

static void select(RomListScreen &screen, const char *title) {
    CHECK(screen.state == RomListScreen::LIST);
    for (int i = 0; i < screen.count; i++)
        if(strcmp(screen.entries[i].title, title) == 0) {
            screen.selected = i;
            return;
        }
    CHECK(!"title is in the list");
}

// Returns how many steps the copy took
static int waitForCopy(RomListScreen &screen) {
    int steps = 0;
    for (; screen.state == RomListScreen::COPYING; steps++) {
        screen.update(17);
        screen.draw(&display);
    }
    return steps;
}

static void leaveGame(RomListScreen &screen) {
    CHECK(screen.state == RomListScreen::PLAYING);
    screen.keyPressed(KEY_SELECT);
    for (int i = 0; i < 100 && screen.state == RomListScreen::PLAYING; i++) {
        screen.update(17);
        screen.draw(&display);
        screen.keyDown(KEY_SELECT);
    }
    screen.keyReleased(KEY_SELECT);
    CHECK(screen.state == RomListScreen::LIST && !display.hasPicture());
}

static void testMessages() {
    exits = 0;
    card.insert(CARD_NONE, 0);
    RomListScreen screen(onReturn, NULL, 0, 1);
    CHECK(shows(screen, "No SD card found"));
    show(screen, "nocard");
    card.insert(CARD_LARGE, CARD_SECTORS);
    press(screen, KEY_A);
    CHECK(shows(screen, "Format the SD card as FAT32"));
    formatCard();
    press(screen, KEY_A);
    CHECK(shows(screen, "No games in the folder roms"));
    press(screen, KEY_SELECT);
    CHECK(exits == 1);
}

static void testList() {
    formatCard();
    CHECK(f_mkdir("/roms") == FR_OK && f_mkdir("/roms/folder.gb") == FR_OK);
    std::vector<uint8_t> small(16);
    writeFile(TIGER, small);
    writeFile("/roms/._Tiger.gbc", small);
    writeFile("/roms/Notes.txt", small);
    writeFile("/roms/zebra.GB", small);
    writeFile("/Apple_Game [b1].gb", small);
    writeFile("/roms/\xe3\x82\xb2\xe3\x83\xbc.gb", small); // Japanese
    writeFile("/roms/Cafe\xcc\x81.gb", small);
    writeFile("/roms/A very long name that does not fit on the display at all, and goes on, and on, and on.gbc", small);

    RomListScreen screen(onReturn, NULL, 0, 1);
    const char *titles[] = {"A very long name that does not fit on the displa", "Apple Game", "Cafe", NULL, "Tigers Quest - Ete", "zebra"};
    CHECK(screen.state == RomListScreen::LIST && screen.count == 6);
    for (int i = 0; i < 6; i++)
        CHECK(titles[i] == NULL ? strncmp(screen.entries[i].title, "Game ", 5) == 0 : strncmp(screen.entries[i].title, titles[i], 47) == 0);
    CHECK(strcmp(screen.entries[4].details, "USA Europe Rev 1") == 0);

    // Stays inside of the list
    press(screen, KEY_UP);
    CHECK(screen.selected == 0);
    press(screen, KEY_RIGHT);
    CHECK(screen.selected == 5);
    press(screen, KEY_DOWN);
    press(screen, KEY_UP);
    CHECK(screen.selected == 4);
    show(screen, "list");
    for (int i = 0; i < 40; i++)
        screen.keyDown(KEY_UP);
    CHECK(screen.selected == 0);
    // Far too small to be a game
    press(screen, KEY_A);
    CHECK(shows(screen, "This is not a Game Boy game"));
    press(screen, KEY_A);
    CHECK(screen.state == RomListScreen::LIST);
}

static void testManyGames() {
    formatCard();
    CHECK(f_mkdir("/roms") == FR_OK);
    char name[32];
    for (int i = 0; i < 600; i++) {
        snprintf(name, sizeof(name), "/roms/Game %03d.gb", (i * 7) % 600);
        writeFile(name, {1});
    }
    RomListScreen screen(onReturn, NULL, 0, 1);
    // As many as half of the free memory can hold
    CHECK(screen.count == std::min(MAX_GAMES, (int)(32 * 1024 / sizeof(RomEntry))));
    for (int i = 1; i < screen.count; i++)
        CHECK(strcmp(screen.entries[i - 1].title, screen.entries[i].title) < 0);
    screen.selected = screen.count - 1;
    show(screen, "many");
}

static void testGames() {
    formatCard();
    CHECK(f_mkdir("/roms") == FR_OK);
    std::vector<uint8_t> tiger = makeRom(3, 0x1b, 'T'), other = makeRom(1, 0x01, 'O'), largest = makeRom(7, 0x19, 'L');
    writeFile(TIGER, tiger);
    writeFile("/roms/Other.gb", other);
    writeFile("/roms/Largest.gb", largest);
    std::vector<uint8_t> huge = makeRom(1, 0x19, 'H'), damaged = other;
    huge[ROM_SIZE_CODE] = 8;
    huge[ROM_CHECKSUM] -= 7;
    writeFile("/roms/Huge.gb", huge);
    damaged[ROM_TITLE + 3] ^= 1;
    writeFile("/roms/Damaged.gb", damaged);
    writeFile("/roms/Short.gb", std::vector<uint8_t>(tiger.begin(), tiger.end() - 1));

    memset(romFlash, 0xa5, sizeof(romFlash)); // Left there by older firmware
    for (uint8_t &byte : gameFlash)
        byte = 0xff;
    exits = 0;
    RomListScreen screen(onReturn, NULL, 0, 1);

    const char *problems[][2] = {{"Huge", "This game is too large"}, {"Damaged", "This is not a Game Boy game"}, {"Short", "The file is incomplete"}};
    for (auto &problem : problems) {
        select(screen, problem[0]);
        press(screen, KEY_A);
        CHECK(shows(screen, problem[1]));
        press(screen, KEY_SELECT);
        CHECK(screen.state == RomListScreen::LIST && exits == 0);
    }
    CHECK(romErases == 0);

    // The first time it is copied, then it starts at once
    select(screen, "Tigers Quest - Ete");
    press(screen, KEY_A);
    for (int i = 0; i < 6; i++)
        screen.update(17);
    show(screen, "copy");
    CHECK(waitForCopy(screen) > 0 && memcmp(romFlash, tiger.data(), tiger.size()) == 0);
    for (int i = 0; i < 30; i++) {
        screen.update(17);
        screen.draw(&display);
    }
    CHECK(screen.game->gb != NULL && screen.game->hasBattery && screen.entries == NULL);
    screen.game->cartRam[5] = 77;
    screen.game->cartRamChanged = true;
    leaveGame(screen);
    CHECK(strcmp(screen.entries[screen.selected].title, "Tigers Quest - Ete") == 0);
    int erases = romErases;
    press(screen, KEY_A);
    CHECK(screen.state == RomListScreen::PLAYING && romErases == erases);
    screen.draw(&display);
    CHECK(screen.game->cartRam[5] == 77); // Found its save
    leaveGame(screen);

    // Another game replaces it
    for (auto &game : {std::make_pair("Largest", &largest), std::make_pair("Other", &other), std::make_pair("Tigers Quest - Ete", &tiger)}) {
        select(screen, game.first);
        press(screen, KEY_A);
        CHECK(waitForCopy(screen) > 0 && screen.state == RomListScreen::PLAYING);
        CHECK(memcmp(romFlash, game.second->data(), game.second->size()) == 0);
        screen.draw(&display);
        CHECK(screen.game->gb != NULL);
        leaveGame(screen);
    }

    // A game that was only partly copied is not used, however it ended
    for (int way = 0; way < 4; way++) {
        select(screen, "Other");
        press(screen, KEY_A);
        waitForCopy(screen);
        leaveGame(screen);
        select(screen, "Largest");
        press(screen, KEY_A);
        for (int i = 0; i < 5; i++)
            screen.update(17);
        CHECK(screen.state == RomListScreen::COPYING);
        if(way == 0)
            press(screen, KEY_SELECT);
        else if(way == 1) {
            card.type = CARD_NONE;
            waitForCopy(screen);
            CHECK(shows(screen, "Cannot read the SD card"));
            press(screen, KEY_A);
            CHECK(shows(screen, "No SD card found"));
            card.type = CARD_LARGE;
            press(screen, KEY_A);
        } else if(way == 2) {
            romFlashBroken = true;
            waitForCopy(screen);
            romFlashBroken = false;
            CHECK(shows(screen, "Cannot store the game"));
            press(screen, KEY_A);
        } else { // Switched off
            RomListScreen restarted(onReturn, NULL, 0, 1);
            select(restarted, "Other");
            press(restarted, KEY_A);
            CHECK(restarted.state == RomListScreen::COPYING);
            press(restarted, KEY_B);
            press(screen, KEY_SELECT);
        }
        for (const char *title : {"Other", "Largest"}) {
            select(screen, title);
            press(screen, KEY_A);
            CHECK(screen.state == RomListScreen::COPYING);
            press(screen, KEY_SELECT);
        }
    }

    // Warns when there is no space for saves, but only for games that save
    CHECK(exits == 0);
    for (uint8_t &byte : gameFlash)
        byte = 0xff;
    std::vector<uint8_t> save(8192, 1);
    uint8_t clock[GAME_CLOCK_SIZE] = {};
    for (uint32_t id = 1; id <= 8; id++)
        CHECK(storeGameSave(id, save.data(), save.size(), clock));
    select(screen, "Other");
    press(screen, KEY_A);
    waitForCopy(screen);
    leaveGame(screen);
    select(screen, "Tigers Quest - Ete");
    press(screen, KEY_A);
    waitForCopy(screen);
    CHECK(screen.state == RomListScreen::WARNING);
    show(screen, "warning");
    press(screen, KEY_SELECT);
    CHECK(screen.state == RomListScreen::LIST);
    press(screen, KEY_A);
    press(screen, KEY_A);
    leaveGame(screen);
    press(screen, KEY_B);
    CHECK(exits == 1);
}

// Usage: romlist_test [folder for screenshots]
int main(int argc, char **argv) {
    folder = argc > 1 ? argv[1] : "";
    if(!freopen("/dev/null", "w", stdout))
        return 1;
    testMessages();
    testList();
    testManyGames();
    testGames();
    fprintf(stderr, "Game list passed\n");
    return 0;
}
