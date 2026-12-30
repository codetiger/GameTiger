// Runs the home screen with programs on a simulated microSD card, and the screen that
// starts them

#include <setjmp.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <memory>
#include <string>
#include <vector>

// The test looks at the inside of the screens
#define private public
#define protected public
#include "engine/assets.cpp"
#include "engine/cardsave.cpp"
#include "engine/font.cpp"
#include "engine/framebuffer.cpp"
#include "engine/gamesave.cpp"
#include "engine/image.cpp"
#include "engine/romstore.cpp"
#include "engine/sound.cpp"
#include "engine/text.cpp"
#include "engine/theme.cpp"
#include "../src/screens/appscreen.cpp"
#include "../src/screens/menuapps.cpp"
#include "../src/screens/menuassets.cpp"
#include "../src/screens/menuscreen.cpp"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#include "gameflash.h"
#include "simcard.h"
#include "testsettings.h"

// Replaces engine/common.cpp
timetype getTime() { return 0; }
uint16_t getTimeDiffMS(timetype start) { return 0; }
size_t getFreeMemory() { return 64 * 1024; }

// Replaces screens/registry.cpp, with the entries of the firmware
static Screen *createNothing(ReturnCallback, HighScoreCallback, uint32_t, uint8_t) { return NULL; }
const ScreenInfo screenRegistry[] = {
    {SETTINGSSCREEN, "Settings", "Sound, USB", 0, createNothing, 0, {}},
    {APPSCREEN, "Programs", "From SD card", 0, createNothing, 0, {}},
    {ABOUTSCREEN, "About", "Who made this", 1, createNothing, 0, {}},
};
const uint8_t screenCount = 3, homeScreenCount = 3;
int8_t findScreen(uint8_t screenId) {
    for (uint8_t i = 0; i < screenCount; i++)
        if(screenRegistry[i].id == screenId)
            return i;
    return -1;
}

#define CARD_SECTORS (64 * 2048)

static Display display;
static int exits;
static std::string folder;

static void onReturn(int8_t, uint8_t) {
    exits++;
}

static void writeFile(const char *path, const std::vector<uint8_t> &data) {
    FIL file;
    UINT size;
    CHECK(f_open(&file, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
    CHECK(f_write(&file, data.data(), data.size(), &size) == FR_OK && size == data.size());
    CHECK(f_close(&file) == FR_OK);
}

static void formatCard(uint32_t sectors = CARD_SECTORS) {
    static uint8_t work[4096];
    MKFS_PARM format = {FM_FAT | FM_FAT32, 0, 0, 0, 0};
    card.insert(CARD_LARGE, sectors);
    CHECK(openStorage() == STORAGE_UNKNOWN_FORMAT);
    CHECK(f_mkfs("", &format, work, sizeof(work)) == FR_OK && openStorage() == STORAGE_READY);
}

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

static int openedScreen, openedOption;
static void onOpen(int8_t id, uint8_t option) {
    CHECK(option == 1 || option == APP_OPTION_CONTINUE);
    openedScreen = id;
    openedOption = option;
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
    // Settings from the registry, then the programs by name, and About
    const char *names[] = {"Settings", "Adventure", "Broken", "Cut", "Doom", "No icon", "Old", "PC Emulator", "About"};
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
    CHECK(waitForCopy(menu) > 0 && openedScreen == APPSCREEN && openedOption == 1);
    CHECK(testSettings.lastApp == app.id && testSettings.lastGame == 0);
    setVolume(5);
    {
        AppScreen screen(onReturn, NULL, 0, 1);
        CHECK(screen.isIntact && strcmp(screen.title, "Doom") == 0);
        screen.draw(&display);
        if(!folder.empty())
            display.save((folder + "/app-keys.ppm").c_str());
        programStarts = 0;
        screen.update(17);
        screen.keyPressed(KEY_UP);
        CHECK(programStarts == 0);
        screen.keyPressed(KEY_A);
        CHECK(programStarts == 1 && programVolume == 64 && programValue == 0);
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
    CHECK(menu.copy == NULL && openedScreen == -1 && testSettings.lastApp != app.id);

    // After a program, the home screen shows it again, and Start goes on with its last game
    testSettings.lastApp = app.id;
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        CHECK(strcmp(selectedName(again), "Doom") == 0 && again.hasLastApp());
        pressMenu(again, KEY_RIGHT);
        again.keyPressed(KEY_START);
        CHECK(strcmp(selectedName(again), "Doom") == 0 && again.copy != NULL);
        CHECK(waitForCopy(again) > 0 && openedScreen == APPSCREEN && openedOption == APP_OPTION_CONTINUE);
        AppScreen screen(onReturn, NULL, 0, APP_OPTION_CONTINUE);
        programStarts = 0;
        screen.update(17);
        CHECK(programStarts == 1 && programValue == APP_CONTINUE);
    }
    // A damaged program does not start
    std::vector<uint8_t> damaged = doom;
    damaged[299999] ^= 1;
    writeFile("/apps/doom.tiger", damaged);
    eraseRomBlock(ROM_AREA_SIZE / ROM_BLOCK_SIZE - 1); // The time of files does not change in this test, so it looks the same
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        pressMenu(again, KEY_A);
        waitForCopy(again);
        AppScreen screen(onReturn, NULL, 0, 1);
        programStarts = 0;
        screen.update(17);
        screen.keyPressed(KEY_A);
        CHECK(!screen.isIntact && programStarts == 0);
        screen.draw(&display);
    }
    // A program without keys shows its own, so it starts at once
    std::vector<uint8_t> noKeys = makeApp(100000, "Python", 0x4c66d8);
    memset(&noKeys[offsetof(AppHeader, keys)], 0, APP_KEYS_SIZE);
    writeFile("/apps/python.tiger", noKeys);
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        selectApp(again, "Python");
        pressMenu(again, KEY_A);
        waitForCopy(again);
        CHECK(openedScreen == APPSCREEN && openedOption == 1);
        AppScreen screen(onReturn, NULL, 0, 1);
        programStarts = 0;
        screen.update(17);
        CHECK(screen.isIntact && programStarts == 1 && programValue == 0);
    }
    CHECK(f_unlink("/apps/python.tiger") == FR_OK);
    // Without the file, Start does nothing
    CHECK(f_unlink("/apps/doom.tiger") == FR_OK);
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        CHECK(!again.hasLastApp() && strcmp(selectedName(again), "Adventure") == 0);
    }
    // Neither without a card
    card.type = CARD_NONE;
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        CHECK(again.appCount == 0 && !again.hasLastApp());
        again.draw(&display);
    }
}

// A firmware that brings programs in the flash shows them without a card
static void testBundle() {
    const int slotBlocks = 60;
    const uint32_t slotEnd = APP_ADDRESS + slotBlocks * ROM_BLOCK_SIZE;
    const std::vector<uint8_t> python = makeApp(150000, "Python", 0x4c66d8), media = makeApp(70000, "Media", 0x8a4cd0);
    std::vector<uint8_t> old = media;
    old[4] = 2; // The version
    memcpy(firmwareFlash + 0x80000, python.data(), python.size());
    memcpy(romFlash + slotBlocks * ROM_BLOCK_SIZE, media.data(), media.size());
    memcpy(romFlash + slotBlocks * ROM_BLOCK_SIZE + 0x20000, old.data(), old.size());
    appBundle = {APP_BUNDLE_MAGIC, 5, slotEnd, 0, {
        {0x10080000, (uint32_t)python.size()},
        {slotEnd, (uint32_t)media.size()},
        {slotEnd + 0x20000, (uint32_t)old.size()}, // Does not fit this firmware
        {APP_ADDRESS, (uint32_t)media.size()}, // Not in the slot
        {APP_BUNDLE_ADDRESS - 100, (uint32_t)media.size()}, // Not in the free part of the firmware's area
    }};
    card.type = CARD_NONE;
    testSettings = Settings();
    openedScreen = -1;
    MenuScreen menu(onOpen, NULL, 0);
    const char *names[] = {"Settings", "Media", "Python", "About"};
    CHECK(menu.itemCount == 4 && menu.appCount == 2);
    for (int i = 0; i < 4; i++) {
        menu.select(i);
        CHECK(strcmp(selectedName(menu), names[i]) == 0);
    }
    selectApp(menu, "Python");
    const MenuApp &app = menu.apps[menu.items[menu.selected].app];
    CHECK(app.status == RomCopy::READY && app.flash != NULL && strcmp(app.text, "A test of Python") == 0 && menu.largeApp == menu.items[menu.selected].app);
    showMenu(menu, "bundle");

    // Copies it from the flash, up to the slot's end
    const std::vector<uint8_t> behind(romFlash + slotBlocks * ROM_BLOCK_SIZE, romFlash + ROM_AREA_SIZE);
    menu.keyPressed(KEY_A);
    CHECK(waitForCopy(menu) > 0 && openedScreen == APPSCREEN && testSettings.lastApp == app.id);
    CHECK(RomCopy::getRomSize() == 150000 && memcmp(RomCopy::getRom(), python.data(), 150000) == 0);
    CHECK(memcmp(romFlash + slotBlocks * ROM_BLOCK_SIZE, behind.data(), behind.size()) == 0);
    {
        AppScreen screen(onReturn, NULL, 0, 1);
        CHECK(screen.isIntact && strcmp(screen.title, "Python") == 0);
    }
    // Again without a copy, and Start goes on with it
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        CHECK(strcmp(selectedName(again), "Python") == 0 && again.hasLastApp());
        again.keyPressed(KEY_START);
        CHECK(again.copy == NULL && openedOption == APP_OPTION_CONTINUE);
    }

    // A program on the card replaces the one with the same name, and the others join
    formatCard();
    CHECK(f_mkdir("/apps") == FR_OK);
    const std::vector<uint8_t> newer = makeApp(80000, "Media", 0x123456);
    writeFile("/apps/media.tiger", newer);
    writeFile("/apps/doom.tiger", makeApp(100000, "Doom", 0xc83a1c));
    writeFile("/apps/python.tiger", std::vector<uint8_t>(1000, 'a')); // Does not replace a working one
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        const char *withCard[] = {"Settings", "Doom", "Media", "Python", "python", "About"};
        CHECK(again.itemCount == 6);
        for (int i = 0; i < 6; i++) {
            again.select(i);
            CHECK(strcmp(selectedName(again), withCard[i]) == 0);
        }
        selectApp(again, "Media");
        CHECK(again.apps[again.items[again.selected].app].flash == NULL && again.apps[again.items[again.selected].app].accent == 0x123456);
        selectApp(again, "Python");
        CHECK(again.apps[again.items[again.selected].app].flash != NULL);
    }
    appBundle = {};
    card.type = CARD_NONE;
    {
        MenuScreen again(onOpen, NULL, findScreen(APPSCREEN));
        CHECK(again.appCount == 0);
    }
}

// Usage: apps_test [folder for screenshots]
int main(int argc, char **argv) {
    if(!freopen("/dev/null", "w", stdout))
        return 1;
    folder = argc > 1 ? argv[1] : "";
    testApps();
    testBundle();
    fprintf(stderr, "Programs on the home screen passed\n");
    return 0;
}
