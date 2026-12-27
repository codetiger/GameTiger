#include <stdio.h>
#include <stdlib.h>

#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "pico/rand.h"
#include "pico/stdlib.h"

#include "drivers/audio.h"
#include "drivers/battery.h"
#include "drivers/display.h"
#include "drivers/keyboard.h"
#include "drivers/program.h"
#include "engine/batteryicon.h"
#include "engine/common.h"
#include "engine/savedata.h"
#include "engine/sound.h"
#include "engine/theme.h"
#include "screens/menuscreen.h"
#include "screens/registry.h"
#include "screens/splashscreen.h"

// Frame time of the Game Boy, 59.7 frames per second. The emulator runs one of
// its frames per loop, so this also sets its speed.
#define FRAME_TIME_US 16742

Screen *screen;
bool shouldSwitchScreen;
uint8_t newScreenId, newOption;

void highScoreHandler(uint32_t highscore) {
    saveHighScore(screen->screenId, highscore);
}

void backHandler(int8_t menu, uint8_t option) {
    newScreenId = menu;
    newOption = option;
    shouldSwitchScreen = true;
}

void checkScreenSwitch() {
    if(!shouldSwitchScreen)
        return;

    // A screen passes its own id to leave it. Built-in games go back to their list.
    if(newScreenId == screen->screenId && findScreen(newScreenId) >= homeScreenCount) {
        newScreenId = PYTHONSCREEN;
        newOption = 1;
    }
    int8_t index = findScreen(newScreenId);
    bool isOpened = newScreenId != screen->screenId && index >= 0 && screenRegistry[index].create != NULL;
    // Delete the old screen first, as there may not be enough memory for both
    delete screen;
    if(isOpened)
        screen = screenRegistry[index].create(backHandler, highScoreHandler, getHighScore(newScreenId), newOption);
    else
        screen = new MenuScreen(backHandler, highScoreHandler, index >= 0 ? index : 0);
    shouldSwitchScreen = false;
}

int main(int argc, char *argv[]) {
    const bool isBack = handleProgramNote();

    sleep_ms(50);
    vreg_set_voltage(VREG_VOLTAGE_1_20);
    sleep_ms(1);
    set_sys_clock_khz(266 * 1000, true);
    sleep_ms(50);

    stdio_init_all();
#ifndef NDEBUG
    sleep_ms(1000); // Time for a computer to connect and see the first messages
#endif

    printf("[Main] Starting\n");
    srand(get_rand_32());
    loadSaveData();
    setVolume(getSettings().volume);
    setMusicEnabled(getSettings().music);
    initAudio();
    Display *display = new Display();
    display->initDMAChannel();
    display->initSequence();
    display->clear(THEME_BACKGROUND);
    display->update();

    Battery &battery = Battery::instance();
    KeyBoard *keyboard = new KeyBoard();
    if(isBack) {
        // The emulator goes back to its disks, like the ones for games
        if(getSettings().lastGame == X86SCREEN)
            screen = screenRegistry[findScreen(X86SCREEN)].create(backHandler, highScoreHandler, 0, 1);
        else
            screen = new MenuScreen(backHandler, highScoreHandler, findScreen(DOOMSCREEN));
    }
    else
        screen = new SplashScreen(*backHandler, *highScoreHandler, 0, 1);

    timetype lastUpdate = getTime();
    uint32_t nextFrame = time_us_32();
    bool close = false;
    while (!close) {
        uint16_t deltaTimeMS = getTimeDiffMS(lastUpdate);
        lastUpdate = getTime();

        screen->update(deltaTimeMS);
        keyboard->checkKeyState(screen);
        screen->draw(display);

        battery.sample();
        if(!screen->isFullScreen())
            drawBatteryIcon(display);
        display->update();
        checkScreenSwitch();

        // Wait for the next frame. Make up for a slightly late frame, but not for more.
        nextFrame += FRAME_TIME_US;
        int32_t wait = nextFrame - time_us_32();
        if(wait > 0)
            sleep_us(wait);
        else if(wait < -FRAME_TIME_US)
            nextFrame = time_us_32();
    }

    return EXIT_SUCCESS;
}
