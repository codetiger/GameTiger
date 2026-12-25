#include "drivers/keyboard.h"

#include <stdio.h>

#include "hardware/gpio.h"

static const uint8_t pinId[KEY_COUNT] = {KEY_UP_PIN, KEY_DOWN_PIN, KEY_LEFT_PIN, KEY_RIGHT_PIN, KEY_A_PIN, KEY_B_PIN, KEY_START_PIN, KEY_SELECT_PIN};

bool isKeyDown(uint8_t key) {
    return !gpio_get(pinId[key]);
}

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
        bool keyState = isKeyDown(i);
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
