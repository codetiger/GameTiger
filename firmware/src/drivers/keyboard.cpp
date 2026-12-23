#include "drivers/keyboard.h"

#include <stdio.h>

#include "hardware/gpio.h"

KeyBoard::KeyBoard() {
    printf("[Keyboard] driver loading...\n");
    for (uint8_t i = 0; i < KEY_COUNT; i++)
        this->prevKeyState[i] = false;

    for (uint8_t i = 0; i < KEY_COUNT; i++) {
        gpio_init(pinId[i]);
        gpio_set_dir(pinId[i], GPIO_IN);
        gpio_pull_up(pinId[i]);
    }
    this->lastRepeat = getTime();
    printf("[Keyboard] Done\n");
}

KeyBoard::~KeyBoard() {
}

void KeyBoard::checkKeyState(Screen *screen) {
    bool repeat = getTimeDiffMS(this->lastRepeat) >= KEY_REPEAT_MS;
    if(repeat)
        this->lastRepeat = getTime();

    for (uint8_t i = 0; i < KEY_COUNT; i++) {
        bool keyState = !gpio_get(pinId[i]);
        if (this->prevKeyState[i] != keyState) {
            if (keyState) {
                screen->keyPressed(i);
            } else
                screen->keyReleased(i);
        } else if(keyState && repeat)
            screen->keyDown(i);
        this->prevKeyState[i] = keyState;
    }
}
