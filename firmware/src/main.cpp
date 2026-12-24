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
#include "engine/batteryicon.h"
#include "engine/common.h"
#include "engine/savedata.h"
#include "engine/sound.h"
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

    int8_t index = findScreen(newScreenId);
    if(screen->screenId == ScreenEnum::MENUSCREEN) {
        if(index >= 0) {
            delete screen;
            screen = screenRegistry[index].create(backHandler, highScoreHandler, getHighScore(newScreenId), newOption);
        } else
            printf("[Main] Unknown screen: %d\n", newScreenId);
    } else {
        // Return to the menu with the screen we came from selected
        delete screen;
        screen = new MenuScreen(backHandler, highScoreHandler, index >= 0 ? index : 0, newOption);
    }
    shouldSwitchScreen = false;
}

int main(int argc, char *argv[]) {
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
    display->clear(Color(255, 255, 255));
    display->update();

    Battery &battery = Battery::instance();
    KeyBoard *keyboard = new KeyBoard();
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
