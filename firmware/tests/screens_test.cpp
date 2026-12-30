// Runs the screens of the firmware on a computer: the home screen without a card, and About.
// apps_test.cpp has the programs on the home screen.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

// The test looks at the inside of the screens
#define private public
#define protected public
#include "drivers/keyboard.h"
#include "engine/storage.h"
#include "engine/theme.h"
#include "screens/aboutscreen.h"
#include "screens/menuscreen.h"
#include "screens/registry.h"
#undef private
#undef protected

#include "testsettings.h"

#define CHECK(condition) \
    do { if(!(condition)) { printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#define FRAME_MS 17

// Replaces engine/common.cpp
timetype getTime() { return 0; }
uint16_t getTimeDiffMS(timetype start) { return 0; }
size_t getFreeMemory() { return 64 * 1024; }
StorageStatus openStorage() { return STORAGE_NO_CARD; }

// Replace screens/menuapps.cpp and the copy of engine/romstore.cpp, which need a card
const RomFormat appFormat = {};
MenuApp *findApps(int, int &count, bool) { count = 0; return NULL; }
bool readLargeIcon(const MenuApp &, uint8_t *) { return false; }
RomCopy::Status RomCopy::open(const RomEntry &) { abort(); }
RomCopy::Status RomCopy::openFlash(const uint8_t *, uint32_t, uint32_t) { abort(); }
RomCopy::Status RomCopy::step() { abort(); }
void RomCopy::close() {}

// Replaces screens/registry.cpp, with an entry that does not work yet
static Screen *createNothing(ReturnCallback, HighScoreCallback, uint32_t, uint8_t) { return NULL; }
const ScreenInfo screenRegistry[] = {
    {APPSCREEN, "Programs", "From SD card", 0, createNothing, 0, {}},
    {SETTINGSSCREEN, "Settings", "Sound, USB", 0, createNothing, 0, {}},
    {VIDEOSCREEN, "Later", "", 1, NULL, 0, {}},
    {ABOUTSCREEN, "About", "Who made this", 1, createNothing, 0, {}},
};
const uint8_t screenCount = 4, homeScreenCount = 4;
int8_t findScreen(uint8_t screenId) {
    for (uint8_t i = 0; i < screenCount; i++)
        if(screenRegistry[i].id == screenId)
            return i;
    return -1;
}

static Display display;
static int exits;
static void onReturn(int8_t, uint8_t) { exits++; }
static void onHighScore(uint32_t) {}

static int openedScreen, openedOption;
static void onOpen(int8_t id, uint8_t option) {
    openedScreen = id;
    openedOption = option;
}

static void testMenu(const char *folder) {
    // Without a card, only the entries of the registry
    MenuScreen menu(onOpen, onHighScore, 0);
    CHECK(menu.itemCount == 3 && menu.selected == 0);
    auto press = [&](std::initializer_list<uint8_t> keys) {
        for (uint8_t key : keys) {
            menu.keyPressed(key);
            for (int i = 0; i < 40; i++) {
                menu.update(16);
                if(i % 4 == 0)
                    menu.draw(&display);
            }
            CHECK(menu.position == menu.selected * 256);
            menu.draw(&display);
        }
    };
    auto save = [&](const char *name) {
        if(folder != NULL)
            display.save((std::string(folder) + "/" + name + ".ppm").c_str());
    };
    // The row goes on at both ends
    press({KEY_UP, KEY_LEFT});
    CHECK(menu.selected == 1);
    press({KEY_RIGHT, KEY_DOWN, KEY_RIGHT});
    CHECK(menu.selected == 1);
    press({KEY_RIGHT, KEY_A});
    CHECK(menu.selected == 2 && openedScreen == ABOUTSCREEN && openedOption == 1);

    // Entries that do not work yet say so
    openedScreen = -1;
    press({KEY_LEFT, KEY_A});
    CHECK(menu.selected == 1 && menu.showsMissing && openedScreen == -1);
    save("home-missing");
    press({KEY_A});
    CHECK(!menu.showsMissing && openedScreen == -1);

    // No program was started, or it is gone
    press({KEY_START});
    CHECK(openedScreen == -1);
    testSettings.lastApp = 1234;
    press({KEY_START});
    CHECK(openedScreen == -1);
    press({KEY_LEFT});
    save("home");
    CHECK(MenuScreen(onOpen, onHighScore, 3).selected == 2 && MenuScreen(onOpen, onHighScore, 0).selected == 0);
}

static void testAbout(const char *folder) {
    AboutScreen about(onReturn, onHighScore, 0, 1);
    about.draw(&display);
    if(folder != NULL)
        display.save((std::string(folder) + "/about.ppm").c_str());
    const int start = about.textTop;
    for (int i = 0; i < 100; i++)
        about.update(FRAME_MS);
    CHECK(about.textTop == start - 100 * FRAME_MS / 33);
    // Goes around in both directions, also with a key held
    const int height = AboutScreen::getTextHeight();
    for (uint8_t key : {KEY_COUNT, KEY_UP, KEY_DOWN}) {
        int jumps = 0;
        for (int i = 0; i < 2500; i++) {
            const int before = about.textTop;
            about.update(FRAME_MS);
            about.keyDown(key);
            CHECK(about.textTop >= CONTENT_TOP - height && about.textTop <= CONTENT_BOTTOM);
            jumps += abs(about.textTop - before) > 10;
            if(i % 50 == 0)
                about.draw(&display);
            if(folder != NULL && key == KEY_COUNT && i == 900)
                display.save((std::string(folder) + "/about-text.ppm").c_str());
        }
        CHECK(jumps > 0);
    }
    exits = 0;
    about.keyPressed(KEY_A);
    CHECK(exits == 0);
    about.keyPressed(KEY_B);
    CHECK(exits == 1);
}

// Usage: screens_test [folder for screenshots]
int main(int argc, char **argv) {
    testMenu(argc > 1 ? argv[1] : NULL);
    testAbout(argc > 1 ? argv[1] : NULL);
    printf("Screens passed\n");
    return 0;
}
