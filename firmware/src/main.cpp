#include <stdio.h>
#include <stdlib.h>

#include "hardware/clocks.h"
#include "hardware/vreg.h"
#include "pico/rand.h"
#include "pico/stdlib.h"

#include "drivers/battery.h"
#include "drivers/display.h"
#include "drivers/keyboard.h"
#include "engine/common.h"
#include "engine/highscores.h"
#include "screens/menuscreen.h"
#include "screens/registry.h"
#include "screens/splashscreen.h"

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
    sleep_ms(1000);

    printf("[Main] Starting\n");
    srand(get_rand_32());
    loadHighScores();
    Display *display = new Display();
    display->initDMAChannel();
    display->initSequence();
    display->clear(Color(255, 255, 255));
    display->update();

    Battery &battery = Battery::instance();
    KeyBoard *keyboard = new KeyBoard();
    screen = new SplashScreen(*backHandler, *highScoreHandler, 0, 1);

    timetype lastUpdate = getTime();
    bool close = false;
    while (!close) {
        uint16_t deltaTimeMS = getTimeDiffMS(lastUpdate);
        lastUpdate = getTime();

        screen->update(deltaTimeMS);
        keyboard->checkKeyState(screen);
        screen->draw(display);

        battery.drawLevel(display);
        // printf("[Main] FPS: %d\n", int(1000 / deltaTimeMS));
        display->update();
        checkScreenSwitch();
    }

    return EXIT_SUCCESS;
}
