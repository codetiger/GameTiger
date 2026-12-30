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
#include "../src/engine/batterysave.cpp"
#include "../src/engine/cardsave.cpp"
#include "../src/engine/font.cpp"
#include "../src/engine/framebuffer.cpp"
#include "../src/engine/gamesave.cpp"
#undef HEADER_MAGIC
#include "../src/engine/image.cpp"
#include "../src/engine/romstore.cpp"
#include "../src/engine/sound.cpp"
#include "../src/engine/text.cpp"
#include "../src/engine/theme.cpp"
#include "../src/engine/video.cpp"
#include "../src/screens/appscreen.cpp"
#include "../src/screens/menuapps.cpp"
#include "../src/screens/menuscreen.cpp"
#include "../src/screens/gameboygames.cpp"
#include "../src/screens/gameboyscreen.cpp"
#include "../src/screens/nesgames.cpp"
#include "../src/screens/nesscreen.cpp"
#include "../src/screens/romlistscreen.cpp"
#include "../src/screens/videofiles.cpp"
#include "../src/screens/videoscreen.cpp"
#include "../src/nes/apu.cpp"
#include "../src/nes/cartridge.cpp"
#include "../src/nes/cpu.cpp"
#include "../src/nes/nes.cpp"
#include "../src/nes/ppu.cpp"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#include "gameflash.h"
#include "gbgames/demo.h"
#include "nesrom.h"
#include "simcard.h"
#include "testsettings.h"
#include "testregistry.h"

// Replaces engine/common.cpp
timetype getTime() { return 0; }
uint16_t getTimeDiffMS(timetype start) { return 0; }
size_t getFreeMemory() { return 64 * 1024; }
static uint32_t testTime;
uint32_t time_us_32() { return testTime; }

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

static void formatCard(uint32_t sectors = CARD_SECTORS) {
    static uint8_t work[4096];
    MKFS_PARM format = {FM_FAT | FM_FAT32, 0, 0, 0, 0};
    card.insert(CARD_LARGE, sectors);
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

static GameBoyScreen *gameBoy(RomListScreen &screen) {
    return static_cast<GameBoyScreen*>(screen.game);
}

static void testMessages() {
    exits = 0;
    card.insert(CARD_NONE, 0);
    RomListScreen screen(gameBoyGames, onReturn, NULL, 0, 1);
    CHECK(shows(screen, "No SD card found"));
    show(screen, "nocard");
    card.insert(CARD_LARGE, CARD_SECTORS);
    press(screen, KEY_A);
    CHECK(shows(screen, "Format the SD card as FAT32"));
    formatCard();
    press(screen, KEY_A);
    CHECK(shows(screen, "No Game Boy games in the folder roms"));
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

    RomListScreen screen(gameBoyGames, onReturn, NULL, 0, 1);
    const char *titles[] = {"A very long name that does not fit on the displa", "Apple Game", "Cafe", NULL, "Tiger's Quest - \u00c9t\u00e9", "zebra"};
    CHECK(screen.state == RomListScreen::LIST && screen.count == 6);
    for (int i = 0; i < 6; i++)
        CHECK(titles[i] == NULL ? strncmp(screen.entries[i].title, "Game ", 5) == 0 : strncmp(screen.entries[i].title, titles[i], 47) == 0);
    CHECK(strcmp(screen.entries[4].details, "USA, Europe Rev 1") == 0);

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
    RomListScreen screen(gameBoyGames, onReturn, NULL, 0, 1);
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
    RomListScreen screen(gameBoyGames, onReturn, NULL, 0, 1);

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
    select(screen, "Tiger's Quest - \u00c9t\u00e9");
    press(screen, KEY_A);
    for (int i = 0; i < 6; i++)
        screen.update(17);
    show(screen, "copy");
    CHECK(waitForCopy(screen) > 0 && memcmp(romFlash, tiger.data(), tiger.size()) == 0);
    for (int i = 0; i < 30; i++) {
        screen.update(17);
        screen.draw(&display);
    }
    CHECK(gameBoy(screen)->gb != NULL && gameBoy(screen)->save.data != NULL && screen.entries == NULL);
    gameBoy(screen)->cartRam[5] = 77;
    gameBoy(screen)->cartRamChanged = true;
    leaveGame(screen);
    CHECK(strcmp(screen.entries[screen.selected].title, "Tiger's Quest - \u00c9t\u00e9") == 0);
    int erases = romErases;
    press(screen, KEY_A);
    CHECK(screen.state == RomListScreen::PLAYING && romErases == erases);
    screen.draw(&display);
    CHECK(gameBoy(screen)->cartRam[5] == 77); // Found its save
    leaveGame(screen);

    // Another game replaces it
    for (auto &game : {std::make_pair("Largest", &largest), std::make_pair("Other", &other), std::make_pair("Tiger's Quest - \u00c9t\u00e9", &tiger)}) {
        select(screen, game.first);
        press(screen, KEY_A);
        CHECK(waitForCopy(screen) > 0 && screen.state == RomListScreen::PLAYING);
        CHECK(memcmp(romFlash, game.second->data(), game.second->size()) == 0);
        screen.draw(&display);
        CHECK(gameBoy(screen)->gb != NULL);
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
            RomListScreen restarted(gameBoyGames, onReturn, NULL, 0, 1);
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

    CHECK(exits == 0);
}

// A second kind of game, whose files can have any size. The first byte is 'X', and
// the rest is copied without checks.

class OtherGame : public CardGame {
public:
    const uint8_t *rom;
    std::string savePath;

    OtherGame(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, const char *savePath)
        : CardGame(NESSCREEN, rcb, hscb, option), rom(rom), savePath(savePath) {}
    bool finishSave() override { return true; }
    void update(uint16_t) override {}
    void draw(Display *) override {}
    void keyPressed(uint8_t key) override { this->returnCallBack(this->screenId, this->option); }
};

static RomCopy::Status checkOther(FIL &file, uint32_t &size) {
    char first;
    UINT length;
    if(f_read(&file, &first, 1, &length) != FR_OK)
        return RomCopy::READ_ERROR;
    size = f_size(&file);
    return length == 1 && first == 'X' ? RomCopy::COPYING : RomCopy::NOT_A_GAME;
}

static CardGame *createOther(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, uint32_t size, const char *savePath) {
    CHECK(size > 0 && rom[0] == 'X' && size == RomCopy::getRomSize());
    return new OtherGame(rcb, hscb, option, rom, savePath);
}

static const char *const otherFolders[] = {"/roms", NULL};
static const char *const otherExtensions[] = {".xyz", NULL};
static const RomFormat otherFormat = {otherFolders, otherExtensions, ".xyz.sav", checkOther, NULL};
static const CardGameKind otherGames = {NESSCREEN, "Others", false, &otherFormat, "No other games", "This is something else", "", createOther};

static void testOtherKind() {
    formatCard();
    CHECK(f_mkdir("/roms") == FR_OK);
    std::vector<uint8_t> tiger = makeRom(1, 0x01, 'T');
    writeFile("/roms/Same.gb", tiger);
    // Around the sizes in which the copy works, and the largest one
    const uint32_t sizes[] = {1, 4095, 4096, 4097, 16384, 24592, 65536, 65537, MAX_ROM_SIZE};
    std::vector<std::vector<uint8_t>> files;
    for (uint32_t size : sizes) {
        std::vector<uint8_t> file(size);
        for (uint32_t i = 0; i < size; i++)
            file[i] = (i * 2654435761u + size) >> 24;
        file[0] = 'X';
        writeFile(("/roms/Size " + std::to_string(size) + ".XYZ").c_str(), file);
        files.push_back(file);
    }
    writeFile("/roms/Same.xyz", files[3]);
    writeFile("/roms/Wrong.xyz", {'Y', 1, 2});
    writeFile("/roms/Empty.xyz", {});
    std::vector<uint8_t> large(MAX_ROM_SIZE + 1, 'X');
    writeFile("/roms/Large.xyz", large);

    // Each list only has its own kind
    exits = 0;
    RomListScreen games(gameBoyGames, onReturn, NULL, 0, 1), others(otherGames, onReturn, NULL, 0, 1);
    CHECK(games.count == 1 && others.count == 13 && games.screenId == GAMEBOYSCREEN && others.screenId == NESSCREEN);

    const char *problems[][2] = {{"Wrong", "This is something else"}, {"Empty", "This is something else"}, {"Large", "This game is too large"}};
    for (auto &problem : problems) {
        select(others, problem[0]);
        press(others, KEY_A);
        CHECK(shows(others, problem[1]));
        press(others, KEY_A);
    }
    for (size_t i = 0; i < files.size(); i++) {
        for (int again = 0; again < 2; again++) {
            select(others, ("Size " + std::to_string(sizes[i])).c_str());
            press(others, KEY_A);
            CHECK((waitForCopy(others) > 0) == !again);
            CHECK(others.state == RomListScreen::PLAYING);
            CHECK(memcmp(static_cast<OtherGame*>(others.game)->rom, files[i].data(), files[i].size()) == 0);
            press(others, KEY_A);
            others.update(17);
            CHECK(others.state == RomListScreen::LIST);
        }
    }

    // Both kinds share the slot, but not the saves of games with the same name
    for (int i = 0; i < 2; i++) {
        select(others, "Same");
        press(others, KEY_A);
        CHECK(waitForCopy(others) > 0);
        CHECK(static_cast<OtherGame*>(others.game)->savePath == "/saves/Same.xyz.sav");
        press(others, KEY_A);
        others.update(17);
        select(games, "Same");
        press(games, KEY_A);
        CHECK(waitForCopy(games) > 0 && memcmp(romFlash, tiger.data(), tiger.size()) == 0);
        CHECK(strcmp(gameBoy(games)->save.path, "/saves/Same.sav") == 0);
        leaveGame(games);
    }
    CHECK(exits == 0);
}

static std::vector<uint8_t> makeSave(uint32_t size, uint32_t number) {
    std::vector<uint8_t> data(size);
    for (uint32_t i = 0; i < size; i++)
        data[i] = (number * 7919 + i) * 2654435761u >> 24;
    return data;
}

static std::vector<uint8_t> readFile(const char *path) {
    FIL file;
    UINT size;
    if(f_open(&file, path, FA_READ) != FR_OK)
        return {};
    std::vector<uint8_t> data(f_size(&file));
    CHECK(f_read(&file, data.data(), data.size(), &size) == FR_OK && size == data.size());
    f_close(&file);
    return data;
}

static void restartCard() {
    card.type = CARD_LARGE;
    card.writesToPowerCut = -1;
    CHECK(openStorage() == STORAGE_READY);
}

// The number of the save in the file, 0 for none
static int findSave(const char *path, uint32_t size, int count) {
    std::vector<uint8_t> data(size);
    uint8_t clock[GAME_CLOCK_SIZE] = {};
    CardSaveResult result = loadCardSave(path, data.data(), size, clock);
    CHECK(result != CARD_SAVE_ERROR);
    if(result == CARD_SAVE_NONE)
        return 0;
    for (int i = 1; i <= count; i++)
        if(data == makeSave(size, i)) {
            CHECK(clock[0] == i && clock[4] == 1);
            return i;
        }
    CHECK(!"the save is damaged");
}

static bool store(const char *path, uint32_t size, uint8_t number) {
    uint8_t clock[GAME_CLOCK_SIZE] = {number, 0, 0, 0, 1};
    return storeCardSave(path, makeSave(size, number).data(), size, clock);
}

// Cuts the power after every number of written sectors. Can be split into parts
// that run at the same time.
static void testPowerCuts(int part, int parts) {
    int cuts = 0, finished = 0;
    for (uint32_t size : {8 * 1024, 32 * 1024}) {
        for (int before : {0, 1}) { // Without and with an old save
            formatCard(16 * 1024);
            CHECK(store("/saves/Other.sav", size, 9));
            if(before)
                CHECK(store("/saves/Game.sav", size, 1));
            const std::vector<uint8_t> start = card.data;
            bool done = false;
            for (int writes = part; !done; writes += parts) {
                card.data = start;
                restartCard();
                card.writesToPowerCut = writes;
                done = store("/saves/Game.sav", size, 2);
                if(!done) {
                    CHECK(card.type == CARD_NONE);
                    cuts++;
                }
                restartCard();
                // The power also fails while the save is finished
                if(writes % 3 > 0) {
                    card.writesToPowerCut = writes * 7 % 40;
                    finishCardSave();
                    restartCard();
                }
                CHECK(finishCardSave());
                int found = findSave("/saves/Game.sav", size, 2);
                CHECK(done ? found == 2 : found == 2 || found == before);
                finished += !done && found == 2;
                CHECK(findSave("/saves/Other.sav", size, 9) == 9);
                CHECK(store("/saves/Game.sav", size, 3) && store("/saves/Other.sav", size, 4));
                CHECK(findSave("/saves/Game.sav", size, 3) == 3 && findSave("/saves/Other.sav", size, 4) == 4);
            }
        }
    }
    CHECK(cuts > 200 / parts && finished > 100 / parts);
}

static void testUnfinishedSave() {
    // An unfinished save of one game is not lost when another one saves
    formatCard();
    CHECK(store("/saves/Game.sav", 8192, 1));
    card.writesToPowerCut = 25;
    CHECK(!store("/saves/Game.sav", 8192, 2));
    restartCard();
    CHECK(!store("/saves/Other.sav", 8192, 3));
    CHECK(finishCardSave() && findSave("/saves/Game.sav", 8192, 2) == 2 && store("/saves/Other.sav", 8192, 3));
}

// Files that other emulators wrote
static void testOtherFiles() {
    formatCard();
    CHECK(f_mkdir("/saves") == FR_OK);
    std::vector<uint8_t> file = makeSave(8192, 5), data(8192);
    uint8_t clock[GAME_CLOCK_SIZE] = {9, 9, 9, 9, 9};
    writeFile("/saves/a.sav", std::vector<uint8_t>(file.begin(), file.begin() + 2048));
    CHECK(loadCardSave("/saves/a.sav", data.data(), 8192, clock) == CARD_SAVE_LOADED && clock[0] == 9);
    CHECK(memcmp(data.data(), file.data(), 2048) == 0 && data[2048] == 0);
    writeFile("/saves/b.sav", {});
    CHECK(loadCardSave("/saves/b.sav", data.data(), 8192, clock) == CARD_SAVE_NONE);
    for (int footer : {44, 48}) {
        std::vector<uint8_t> withClock = file;
        withClock.resize(8192 + footer);
        for (int i = 0; i < 5; i++)
            withClock[8192 + i * 4] = i + 1;
        withClock[8192 + 40] = 77; // The time
        writeFile("/saves/c.sav", withClock);
        CHECK(loadCardSave("/saves/c.sav", data.data(), 8192, clock) == CARD_SAVE_LOADED && data == file);
        CHECK(clock[0] == 1 && clock[4] == 5);
    }
    clock[0] = 33;
    CHECK(storeCardSave("/saves/c.sav", data.data(), 8192, clock));
    std::vector<uint8_t> written = readFile("/saves/c.sav");
    CHECK(written.size() == 8192 + 48 && written[8192] == 33 && written[8192 + 20] == 33 && written[8192 + 40] == 77);
    CHECK(storeCardSave("/saves/d.sav", data.data(), 8192, NULL) && readFile("/saves/d.sav") == data);
}

static void startGame(RomListScreen &screen, const char *title) {
    select(screen, title);
    press(screen, KEY_A);
    waitForCopy(screen);
    CHECK(screen.state == RomListScreen::PLAYING);
    screen.draw(&display);
    screen.draw(&display);
}

static void change(RomListScreen &screen, uint8_t value) {
    gameBoy(screen)->cartRam[5] = value;
    gameBoy(screen)->cartRamChanged = true;
}

#define SAVE_FILE "/saves/Save.sav"

static uint8_t savedValue() {
    std::vector<uint8_t> file = readFile(SAVE_FILE);
    CHECK(file.size() == 8192);
    return file[5];
}

static void testCardSaves() {
    formatCard();
    CHECK(f_mkdir("/roms") == FR_OK);
    std::vector<uint8_t> rom = makeRom(1, 0x1b, 'S'), flashSave(8192);
    writeFile("/roms/Save.gbc", rom);
    uint32_t id = getGameId(rom.data());
    uint8_t clock[GAME_CLOCK_SIZE] = {};
    auto inFlash = [&] { return loadGameSave(id, flashSave.data(), 8192, clock); };
    for (uint8_t &byte : gameFlash)
        byte = 0xff;

    // A save of older firmware moves to the card
    flashSave[5] = 10;
    CHECK(storeGameSave(id, flashSave.data(), 8192, clock));
    flashSave[5] = 11;
    CHECK(storeGameSave(id, flashSave.data(), 8192, clock));
    RomListScreen screen(gameBoyGames, onReturn, NULL, 0, 1);
    startGame(screen, "Save");
    CHECK(gameBoy(screen)->cartRam[5] == 11 && savedValue() == 11 && !inFlash());

    // Saves about a second after the last change
    change(screen, 12);
    for (int i = 0; i < 50; i++)
        screen.update(17);
    CHECK(savedValue() == 11);
    for (int i = 0; i < 20; i++)
        screen.update(17);
    CHECK(savedValue() == 12 && !inFlash());

    // The card was out for a moment
    card.type = CARD_NONE;
    CHECK(!storeCardSave(SAVE_FILE, flashSave.data(), 8192, NULL));
    card.type = CARD_LARGE;
    card.idle = true;
    change(screen, 13);
    leaveGame(screen);
    CHECK(savedValue() == 13 && !inFlash());

    // Without the card it goes to the flash, and later to the card
    startGame(screen, "Save");
    CHECK(gameBoy(screen)->cartRam[5] == 13);
    change(screen, 14);
    card.type = CARD_NONE;
    screen.keyPressed(KEY_SELECT);
    for (int i = 0; i < 100; i++)
        screen.update(17);
    CHECK(shows(screen, "No SD card found") && inFlash() && flashSave[5] == 14);
    card.type = CARD_LARGE;
    press(screen, KEY_A);
    CHECK(savedValue() == 13);
    startGame(screen, "Save");
    CHECK(gameBoy(screen)->cartRam[5] == 14 && savedValue() == 14 && !inFlash());
    CHECK(readFile(SAVE_FILE ".old")[5] == 13);
    leaveGame(screen);

    // A file that was changed on a computer is used
    std::vector<uint8_t> file = readFile(SAVE_FILE);
    file[5] = 15;
    writeFile(SAVE_FILE, file);
    startGame(screen, "Save");
    CHECK(gameBoy(screen)->cartRam[5] == 15);

    // Tells the player if nothing works
    std::vector<uint8_t> other(8192, 1);
    for (uint32_t i = 1; i <= 8; i++)
        CHECK(storeGameSave(i, other.data(), 8192, clock));
    change(screen, 16);
    card.type = CARD_NONE;
    screen.keyPressed(KEY_SELECT);
    for (int i = 0; i < 100; i++)
        screen.update(17);
    CHECK(shows(screen, "The game could not be saved"));
    card.type = CARD_LARGE;
    press(screen, KEY_A);
    CHECK(savedValue() == 15);

    // Does not start a game when its save cannot be read, as that would replace it
    select(screen, "Save");
    press(screen, KEY_A);
    CHECK(screen.state == RomListScreen::PLAYING);
    // The first draw after the start loads the save
    delete screen.game;
    screen.game = new GameBoyScreen(onGameLeft, NULL, 1, RomCopy::getRom(), SAVE_FILE);
    card.corruptReads = 1000;
    screen.draw(&display);
    CHECK(gameBoy(screen)->errorText != NULL && strcmp(gameBoy(screen)->errorText, "Cannot read the save of this game") == 0);
    card.corruptReads = 0;
    press(screen, KEY_SELECT);
    screen.update(17);
    CHECK(screen.state == RomListScreen::LIST && savedValue() == 15);
}

static NesScreen *nesScreen(RomListScreen &screen) {
    return static_cast<NesScreen*>(screen.game);
}

static void testNes() {
    formatCard();
    CHECK(f_mkdir("/roms") == FR_OK);
    exits = 0;
    {
        RomListScreen empty(nesGames, onReturn, NULL, 0, 1);
        CHECK(shows(empty, "No NES games in the folder roms"));
    }
    // Counts its starts in the memory of the cartridge, and shows Select in the memory
    NesRom rom(0, 1, 0, 2);
    rom.code({0x78, 0xee, 0x05, 0x60}).waitFor(0x80).waitFor(0x80).setPicture(0x3f00).store(0x2007, 0x20).store(0x2001, 0x08);
    const int loop = rom.address();
    rom.code({0xe6, 0x20, 0x4c, loop & 0xff, loop >> 8});
    writeFile("/roms/Counter.nes", rom.file);
    writeFile("/roms/Other.gb", makeRom(1, 0x01, 'O'));
    NesRom strange(5), stopped;
    writeFile("/roms/Strange.nes", strange.file);
    stopped.code({0x02});
    writeFile("/roms/Stopped.nes", stopped.file);
    writeFile("/roms/Short.nes", std::vector<uint8_t>(rom.file.begin(), rom.file.end() - 1));
    writeFile("/roms/Text.nes", std::vector<uint8_t>(100, 'a'));

    RomListScreen screen(nesGames, onReturn, NULL, 0, 1);
    CHECK(screen.count == 5);
    const char *problems[][2] = {{"Strange", "This kind of cartridge does not work yet"}, {"Short", "The file is incomplete"}, {"Text", "This is not a NES game"}};
    for (auto &problem : problems) {
        select(screen, problem[0]);
        press(screen, KEY_A);
        CHECK(shows(screen, problem[1]));
        press(screen, KEY_SELECT);
    }
    for (int start = 1; start <= 3; start++) {
        select(screen, "Counter");
        press(screen, KEY_A);
        waitForCopy(screen);
        for (int i = 0; i < 20; i++) {
            screen.update(17);
            screen.draw(&display);
        }
        NesScreen *game = nesScreen(screen);
        CHECK(game->nes != NULL && game->prgRam[5] == start && display.hasPicture());
        // The picture has its place, and nothing else is drawn except for the battery
        CHECK(display.getPixel(23, 100).value == 0 && display.getPixel(24, 0).value == 0xffff && display.getPixel(279, 239).value == 0xffff && display.getPixel(280, 100).value == 0);
        display.fillRect(Rect2(0, 0, 320, 240), REDCOLOR);
        CHECK(display.getPixel(279, 5).value == 0xffff && display.getPixel(280, 5).value == REDCOLOR.value);
        // Each key is one button
        const uint8_t bits[KEY_COUNT] = {16, 32, 64, 128, 1, 2, 8, 4};
        for (uint8_t key = 0; key < KEY_COUNT; key++) {
            screen.keyPressed(key);
            CHECK(game->buttons == bits[key]);
            screen.keyReleased(key);
            CHECK(game->buttons == 0);
        }
        // The sound keeps a steady distance
        int16_t samples[128];
        for (int i = 0, left = 0; i < 1200; i++) {
            screen.update(17);
            for (left += SAMPLE_RATE * 100 / 5973; left >= 128; left -= 128)
                mixSound(samples, 128);
        }
        CHECK(stream->isPlaying && abs((int)stream->getLevel() - SOUND_LEVEL) < 250);
        if(start == 1)
            show(screen, "nes");
        leaveGame(screen);
        CHECK(stream == NULL);
    }
    FIL file;
    CHECK(f_open(&file, "/saves/Counter.nes.sav", FA_READ) == FR_OK && f_size(&file) == 8192 && f_close(&file) == FR_OK);

    // A game that stops says so, and Select goes back
    select(screen, "Stopped");
    press(screen, KEY_A);
    waitForCopy(screen);
    for (int i = 0; i < 3; i++) {
        screen.draw(&display);
        screen.update(17);
    }
    CHECK(strcmp(nesScreen(screen)->errorText, "The game has crashed") == 0 && !display.hasPicture());
    show(screen, "crash");
    press(screen, KEY_SELECT);
    screen.update(17);
    CHECK(screen.state == RomListScreen::LIST && exits == 0);
}

// Usage: romlist_test [folder for screenshots], or romlist_test --power-cuts part parts
// A program with its entry for the home screen, as sdk/tools/pack.py makes it
static std::vector<uint8_t> makeApp(uint32_t size, const char *name, uint32_t accent) {
    std::vector<uint8_t> file(size + sizeof(AppInfo));
    for (uint32_t i = 0; i < size; i++)
        file[i] = (i * 2654435761u + accent) >> 24;
    AppHeader header = {APP_MAGIC, APP_VERSION, APP_ADDRESS, size, crc32(&file[APP_HEADER_SIZE], size - APP_HEADER_SIZE), sizeof(AppInfo), "",
        "Arrows\tWalk and turn\nA\tShoot, Enter\nB\tOpen doors, Back\nB + arrows\tRun, step aside\nSelect\tNext weapon\nSelect + B\tMap\nStart\tMenu, Save\nHold Select\tLeave the game"};
    snprintf(header.name, sizeof(header.name), "%s", name);
    memcpy(file.data(), &header, sizeof(header));
    std::unique_ptr<AppInfo> info(new AppInfo());
    info->magic = APP_INFO_MAGIC;
    info->accent = accent;
    snprintf(info->text, sizeof(info->text), "A test of %s", name);
    // A ring in the color of the accent, which has a smooth edge
    for (int i = 1; i < 256; i++) {
        info->palette[i] = Color(accent).value;
        info->alphas[i] = i;
    }
    for (int size : {APP_ICON_SIZE, APP_LARGE_ICON_SIZE})
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++) {
                const int dx = 2 * x + 1 - size, dy = 2 * y + 1 - size, distance = abs(dx * dx + dy * dy - size * size / 2) * 4 / size;
                (size == APP_ICON_SIZE ? info->icon : info->largeIcon)[y * size + x] = std::max(0, 255 - distance * 8);
            }
    memcpy(&file[size], info.get(), sizeof(AppInfo));
    return file;
}

static int openedScreen;
static void onOpen(int8_t id, uint8_t option) {
    CHECK(option == 1);
    openedScreen = id;
}

static void pressMenu(MenuScreen &menu, uint8_t key) {
    menu.keyPressed(key);
    for (int i = 0; i < 40; i++)
        menu.update(16);
    menu.draw(&display);
}

static void showMenu(MenuScreen &menu, const char *name) {
    menu.draw(&display);
    if(!folder.empty())
        display.save((folder + "/home-" + name + ".ppm").c_str());
}

static const char *selectedName(MenuScreen &menu) {
    const int app = menu.items[menu.selected].app;
    return app >= 0 ? menu.apps[app].name : screenRegistry[menu.items[menu.selected].screen].name;
}

static void selectApp(MenuScreen &menu, const char *name) {
    for (int i = 0; i < menu.itemCount; i++)
        if(menu.items[i].app >= 0 && strcmp(menu.apps[menu.items[i].app].name, name) == 0) {
            menu.select(i);
            menu.position = i * 256;
            return;
        }
    CHECK(!"the program is on the home screen");
}

// Returns how many steps the copy took
static int waitForCopy(MenuScreen &menu) {
    int steps = 0;
    for (; menu.copy != NULL; steps++) {
        menu.update(17);
        menu.draw(&display);
    }
    return steps;
}

// The home screen shows the programs on the card, with their own names and icons
static void testApps() {
    formatCard();
    testSettings = Settings();
    openedScreen = -1;
    {
        MenuScreen menu(onOpen, NULL, 0);
        CHECK(menu.appCount == 0 && menu.itemCount == homeScreenCount - 1);
    }
    CHECK(f_mkdir("/apps") == FR_OK);
    const std::vector<uint8_t> doom = makeApp(300001, "Doom", 0xc83a1c);
    writeFile("/apps/doom.tiger", doom);
    writeFile("/apps/x86.tiger", makeApp(200000, "PC Emulator", 0x416ba6));
    writeFile("/Zork.tiger", makeApp(100000, "Adventure", 0x5a9c34)); // Also at the top of the card
    writeFile("/apps/._doom.tiger", doom);
    writeFile("/apps/Notes.txt", doom);
    // Files that cannot start are there as well, with their names
    std::vector<uint8_t> old = doom;
    old[4] = 1; // The version
    writeFile("/apps/Old (v1).tiger", old);
    writeFile("/apps/Broken.tiger", std::vector<uint8_t>(1000, 'a'));
    writeFile("/apps/Cut.tiger", std::vector<uint8_t>(doom.begin(), doom.end() - 1));
    std::vector<uint8_t> noIcon = doom;
    noIcon[300001] ^= 1; // The magic of the AppInfo
    writeFile("/apps/No icon.tiger", noIcon);

    MenuScreen menu(onOpen, NULL, 0);
    // Python and Game Boy from the registry, then the programs by name
    const char *names[] = {"Python", "Game Boy", "Adventure", "Broken", "Cut", "Doom", "No icon", "Old", "PC Emulator"};
    CHECK(menu.itemCount == 9 && menu.appCount == 7);
    for (int i = 0; i < 9; i++) {
        menu.select(i);
        CHECK(strcmp(selectedName(menu), names[i]) == 0);
    }
    const std::pair<const char*, RomCopy::Status> problems[] = {{"Broken", RomCopy::NOT_A_GAME}, {"Cut", RomCopy::INCOMPLETE},
        {"No icon", RomCopy::NOT_A_GAME}, {"Old", RomCopy::NOT_SUPPORTED}};
    for (auto &problem : problems) {
        selectApp(menu, problem.first);
        CHECK(menu.apps[menu.items[menu.selected].app].status == problem.second && menu.largeApp != menu.items[menu.selected].app);
        pressMenu(menu, KEY_A);
        CHECK(menu.problem == problem.second && openedScreen == -1);
        if(problem.second == RomCopy::NOT_SUPPORTED)
            showMenu(menu, "app-old");
        pressMenu(menu, KEY_B);
        CHECK(menu.problem == RomCopy::READY && strcmp(selectedName(menu), problem.first) == 0);
    }
    selectApp(menu, "Doom");
    const MenuApp &app = menu.apps[menu.items[menu.selected].app];
    CHECK(app.status == RomCopy::READY && strcmp(app.text, "A test of Doom") == 0 && app.accent == 0xc83a1c && menu.largeApp == menu.items[menu.selected].app);
    showMenu(menu, "app");
    pressMenu(menu, KEY_RIGHT);
    CHECK(strcmp(selectedName(menu), "No icon") == 0);
    showMenu(menu, "app-problem");
    pressMenu(menu, KEY_LEFT);

    // Copies the program, then opens the screen with its keys
    menu.keyPressed(KEY_A);
    CHECK(menu.copy != NULL);
    menu.update(17);
    showMenu(menu, "app-copy");
    CHECK(waitForCopy(menu) > 0 && openedScreen == APPSCREEN);
    CHECK(testSettings.lastGame == APPSCREEN && testSettings.lastTitle == app.id);
    setVolume(5);
    {
        AppScreen screen(onReturn, NULL, 0, 1);
        CHECK(screen.isIntact && strcmp(screen.title, "Doom") == 0);
        screen.draw(&display);
        if(!folder.empty())
            display.save((folder + "/app-keys.ppm").c_str());
        programStarts = 0;
        screen.keyPressed(KEY_UP);
        CHECK(programStarts == 0);
        screen.keyPressed(KEY_A);
        CHECK(programStarts == 1 && programVolume == 64 && programFile == 0);
        exits = 0;
        screen.keyPressed(KEY_B);
        CHECK(exits == 1);
    }
    setVolume(MAX_VOLUME);
    // The flash still has it
    openedScreen = -1;
    pressMenu(menu, KEY_A);
    CHECK(menu.copy == NULL && openedScreen == APPSCREEN);

    // The copy of another one can be cancelled
    openedScreen = -1;
    selectApp(menu, "PC Emulator");
    menu.keyPressed(KEY_A);
    CHECK(menu.copy != NULL);
    pressMenu(menu, KEY_B);
    CHECK(menu.copy == NULL && openedScreen == -1 && testSettings.lastTitle != app.id);

    // After a program, the home screen shows it again, and Start plays it
    testSettings.lastTitle = app.id;
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        CHECK(strcmp(selectedName(again), "Doom") == 0 && again.hasLastGame());
        pressMenu(again, KEY_RIGHT);
        again.keyPressed(KEY_START);
        CHECK(strcmp(selectedName(again), "Doom") == 0 && again.copy != NULL);
        CHECK(waitForCopy(again) > 0 && openedScreen == APPSCREEN);
    }
    // A damaged program does not start
    std::vector<uint8_t> damaged = doom;
    damaged[299999] ^= 1;
    writeFile("/apps/doom.tiger", damaged);
    eraseRomBlock(HEADER_BLOCK); // The time of files does not change in this test, so it looks the same
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        pressMenu(again, KEY_A);
        waitForCopy(again);
        AppScreen screen(onReturn, NULL, 0, 1);
        programStarts = 0;
        screen.keyPressed(KEY_A);
        CHECK(!screen.isIntact && programStarts == 0);
        screen.draw(&display);
    }
    // Without the file, Start does nothing
    CHECK(f_unlink("/apps/doom.tiger") == FR_OK);
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        CHECK(!again.hasLastGame() && strcmp(selectedName(again), "Adventure") == 0);
    }
    // Neither without a card
    card.type = CARD_NONE;
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        CHECK(again.appCount == 0 && !again.hasLastGame());
        again.draw(&display);
    }
}

// Each block mode, against colors that were calculated by hand
static void testVideoBlocks() {
    std::vector<Color> pixels(4 * DISPLAY_WIDTH, Color((uint16_t)0x1234));
    std::vector<uint16_t> data = {1 << 2 | 2 << 4 | 3 << 14, 0xabcd,
        0x0000, 0xffff, 0x8001,
        0x0000, 0xffff, 0x00e4, 0xc000};
    data.resize(data.size() + 9);
    CHECK(drawVideoRow(data.data(), pixels.data()) == data.data() + data.size());
    for (int y = 0; y < 4; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            uint16_t expected = 0x1234;
            if(x >= 4 && x < 8)
                expected = 0xabcd;
            else if(x >= 8 && x < 12)
                expected = (x == 8 && y == 0) || (x == 11 && y == 3) ? 0xffff : 0;
            else if(x >= 28 && x < 32) {
                // The first row has all four, and the last pixel is the fourth one
                const uint16_t colors[] = {0, 0xffff, (uint16_t)(10 | 21 << 5 | 10 << 11), (uint16_t)(20 | 41 << 5 | 20 << 11)};
                expected = y == 0 ? colors[x - 28] : x == 31 && y == 3 ? colors[3] : 0;
            }
            CHECK(pixels[y * DISPLAY_WIDTH + x].value == expected);
        }
}

#define VIDEO_KEYS 60
#define VIDEO_PICTURE_US 33484

// Each key picture has one color, and each picture after it changes one more block. So a
// wrong picture before it is always visible.
static std::vector<uint8_t> makeVideo(int pictures) {
    std::vector<uint8_t> file(VIDEO_HEADER_SIZE);
    VideoHeader header = {VIDEO_MAGIC, VIDEO_VERSION, 320, 240, SAMPLE_RATE, 900, VIDEO_KEYS, VIDEO_PICTURE_US, (uint32_t)pictures, 0, 0};
    std::vector<uint32_t> index;
    auto add = [&](const void *data, size_t size) { file.insert(file.end(), (const uint8_t*)data, (const uint8_t*)data + size); };
    int samples = 0;
    for (int i = 0; i < pictures; i++) {
        const int block = 4799 - i % VIDEO_KEYS * 3;
        std::vector<uint16_t> words;
        for (int j = 0; j < 4800; j++) {
            const bool isKey = i % VIDEO_KEYS == 0;
            if(j % 8 == 0)
                words.push_back(isKey ? 0x5555 : j / 8 == block / 8 ? 1 << block % 8 * 2 : 0);
            if(isKey || j == block)
                words.push_back(1000 + i);
        }
        if(words.size() % 2 == 1)
            words.push_back(0);
        std::vector<int16_t> sound((i + 1) * 725 - i / 6 - samples, 1000);
        if(sound.size() % 2 == 1)
            sound.push_back(1000);
        samples += sound.size();
        VideoPacket packet = {(uint32_t)(sizeof(VideoPacket) + sound.size() * 2 + words.size() * 2), (uint16_t)sound.size(), i % VIDEO_KEYS == 0};
        if(packet.isKey)
            index.push_back(file.size());
        header.largestPacket = std::max(header.largestPacket, packet.size);
        add(&packet, sizeof(packet));
        add(sound.data(), sound.size() * 2);
        add(words.data(), words.size() * 2);
    }
    header.indexStart = file.size();
    add(index.data(), index.size() * 4);
    memcpy(file.data(), &header, sizeof(header));
    return file;
}

static bool showsPicture(int number, int rows = DISPLAY_HEIGHT) {
    const int first = number / VIDEO_KEYS * VIDEO_KEYS;
    for (int y = 0; y < rows; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            const int distance = 4799 - (y / 4 * 80 + x / 4);
            const bool isChanged = distance > 0 && distance % 3 == 0 && distance / 3 <= number - first;
            if(display.getPixel(x, y).value != 1000 + first + (isChanged ? distance / 3 : 0))
                return false;
        }
    return true;
}

static VideoScreen *video(RomListScreen &screen) {
    return static_cast<VideoScreen*>(screen.game);
}

// One frame of the console, which also plays the sound for this long
static void runVideoFrame(RomListScreen &screen, int microseconds = 16742) {
    static int64_t left = 0;
    int16_t samples[128];
    testTime += microseconds;
    for (left += (int64_t)microseconds * 21647; left >= 128 * 1000000ll; left -= 128 * 1000000ll)
        mixSound(samples, 128);
    screen.update(17);
    screen.draw(&display);
}

static void testVideos() {
    testVideoBlocks();
    formatCard();
    exits = 0;
    {
        RomListScreen empty(videoFiles, onReturn, NULL, 0, 1);
        CHECK(shows(empty, "No videos in the folder videos"));
    }
    CHECK(f_mkdir("/videos") == FR_OK);
    const std::vector<uint8_t> good = makeVideo(610);
    std::vector<uint8_t> file = good;
    writeFile("/videos/Good.gtv", good);
    file[4] = 2;
    writeFile("/videos/Newer.gtv", file);
    writeFile("/videos/Short.gtv", std::vector<uint8_t>(good.begin(), good.end() - 1));
    writeFile("/videos/Text.gtv", std::vector<uint8_t>(600, 'a'));
    const int erases = romErases;
    testTime = 0xffffffff - 3000000; // The clock starts again at 0 after three seconds

    RomListScreen screen(videoFiles, onReturn, NULL, 0, 1);
    CHECK(screen.count == 4 && !screen.isFullScreen());
    const char *problems[][2] = {{"Newer", "This video needs another firmware"}, {"Short", "The file is incomplete"}, {"Text", "This is not a GameTiger video"}};
    for (auto &problem : problems) {
        select(screen, problem[0]);
        press(screen, KEY_A);
        CHECK(shows(screen, problem[1]));
        press(screen, KEY_B);
    }

    // Two frames for each picture, and the sound stays at its distance
    select(screen, "Good");
    press(screen, KEY_A);
    CHECK(screen.state == RomListScreen::PLAYING && screen.isFullScreen() && screen.entries == NULL);
    int frames = 0;
    for (; video(screen)->nextPicture == 0; frames++)
        runVideoFrame(screen);
    CHECK(frames < 6 && showsPicture(0));
    for (int i = 1; i < 400; i++) {
        runVideoFrame(screen);
        CHECK((int)video(screen)->nextPicture == i);
        runVideoFrame(screen);
        CHECK((int)video(screen)->nextPicture == i + 1);
        CHECK(stream->isPlaying && abs((int)stream->getLevel() - 900 - 725) < 300);
        if(i % 50 == 7)
            CHECK(showsPicture(i));
    }

    // The bar goes away again, and nothing is lost
    press(screen, KEY_A);
    CHECK(stream == NULL && showsPicture(399, BAR_TOP) && !showsPicture(399));
    show(screen, "video-pause");
    for (int i = 0; i < 20; i++)
        runVideoFrame(screen);
    CHECK(video(screen)->nextPicture == 400);
    press(screen, KEY_A);
    CHECK(showsPicture(399));
    for (int i = 0; i < 20; i++)
        runVideoFrame(screen);
    CHECK(video(screen)->nextPicture > 405 && showsPicture(video(screen)->nextPicture - 1));

    // Ten seconds are about 298 pictures. Goes to the key picture before that.
    press(screen, KEY_LEFT);
    CHECK(video(screen)->nextPicture == 60);
    for (int i = 0; i < 20; i++)
        runVideoFrame(screen);
    CHECK(video(screen)->nextPicture > 65 && showsPicture(video(screen)->nextPicture - 1));
    // Also while paused, and before the start and behind the end
    press(screen, KEY_START);
    const std::pair<uint8_t, int> steps[] = {{KEY_LEFT, 0}, {KEY_RIGHT, 240}, {KEY_RIGHT, 480}, {KEY_RIGHT, 600}, {KEY_RIGHT, 600}, {KEY_LEFT, 300}};
    for (auto &step : steps) {
        press(screen, step.first);
        for (int i = 0; i < 10; i++)
            runVideoFrame(screen);
        CHECK(video(screen)->state == VideoScreen::PAUSED && (int)video(screen)->nextPicture == step.second + 1 && showsPicture(step.second, BAR_TOP));
    }
    // Two at once, and keys while it reads
    press(screen, KEY_RIGHT);
    press(screen, KEY_LEFT);
    press(screen, KEY_A);
    for (int i = 0; i < 20; i++)
        runVideoFrame(screen);
    CHECK(video(screen)->state == VideoScreen::PLAYING && showsPicture(video(screen)->nextPicture - 1));

    // Slow frames: it catches up, and does not lose the sound
    for (int i = 0; i < 60; i++)
        runVideoFrame(screen, i % 10 == 0 ? 60000 : 16742);
    // A long pause of the card
    runVideoFrame(screen, 1500000);
    for (int i = 0; i < 60; i++)
        runVideoFrame(screen);
    CHECK(stream->isPlaying && abs((int)stream->getLevel() - 900 - 362) < 800 && showsPicture(video(screen)->nextPicture - 1));

    // Goes back to the list at the end
    press(screen, KEY_RIGHT);
    for (int i = 0; i < 2000 && screen.state == RomListScreen::PLAYING; i++)
        runVideoFrame(screen);
    CHECK(screen.state == RomListScreen::LIST && stream == NULL && !screen.isFullScreen());

    // Without the card
    select(screen, "Good");
    press(screen, KEY_A);
    for (int i = 0; i < 30; i++)
        runVideoFrame(screen);
    card.type = CARD_NONE;
    for (int i = 0; i < 300; i++)
        runVideoFrame(screen);
    CHECK(strcmp(video(screen)->errorText, "Cannot read the SD card") == 0 && !screen.isFullScreen() && stream == NULL);
    press(screen, KEY_A);
    press(screen, KEY_LEFT);
    card.type = CARD_LARGE;
    press(screen, KEY_B);
    runVideoFrame(screen);
    CHECK(screen.state == RomListScreen::LIST);

    // Damaged files never write or read outside of their memory
    srand(1);
    for (int i = 0; i < 30; i++) {
        file = good;
        for (int j = 0; j < 200; j++)
            file[VIDEO_HEADER_SIZE + rand() % (file.size() - VIDEO_HEADER_SIZE) / (i % 3 * 30 + 1)] = rand();
        if(i == 0) // A packet without a size
            memset(&file[VIDEO_HEADER_SIZE], 0, 4);
        writeFile("/videos/Damaged.gtv", file);
        RomListScreen damaged(videoFiles, onReturn, NULL, 0, 1);
        select(damaged, "Damaged");
        press(damaged, KEY_A);
        for (int j = 0; j < 80 && damaged.state == RomListScreen::PLAYING; j++) {
            runVideoFrame(damaged);
            if(j % 20 == 19)
                press(damaged, KEY_RIGHT);
        }
        CHECK(i > 0 || strcmp(video(damaged)->errorText, "This video is damaged") == 0);
        if(i == 0)
            show(damaged, "video-damaged");
    }
    CHECK(exits == 0 && romErases == erases);
}

int main(int argc, char **argv) {
    if(!freopen("/dev/null", "w", stdout))
        return 1;
    if(argc == 4 && strcmp(argv[1], "--power-cuts") == 0) {
        testPowerCuts(atoi(argv[2]), atoi(argv[3]));
        fprintf(stderr, "Saves on the SD card, part %s passed\n", argv[2]);
        return 0;
    }
    folder = argc > 1 ? argv[1] : "";
    testMessages();
    testList();
    testManyGames();
    testGames();
    testOtherKind();
    testUnfinishedSave();
    testOtherFiles();
    testCardSaves();
    testNes();
    testApps();
    testVideos();
    fprintf(stderr, "Game list passed\n");
    return 0;
}
