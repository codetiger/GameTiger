#include "board_config.h"
#include "engine/common.h"
#include "drivers/display.h"
#include "engine/screen.h"

#ifndef _GAME_TIGER_KEYBOARD_H
#define _GAME_TIGER_KEYBOARD_H

#define KEY_UP 0
#define KEY_DOWN 1
#define KEY_LEFT 2
#define KEY_RIGHT 3
#define KEY_A 4
#define KEY_B 5
#define KEY_START 6
#define KEY_SELECT 7
#define KEY_COUNT 8

// Single letter names for logging, indexed by key id
const char KEY_NAMES[KEY_COUNT] = {'U', 'D', 'L', 'R', 'A', 'B', 'S', 'E'};

class KeyBoard
{
private:
    const uint8_t pinId[KEY_COUNT] = {KEY_UP_PIN, KEY_DOWN_PIN, KEY_LEFT_PIN, KEY_RIGHT_PIN, KEY_A_PIN, KEY_B_PIN, KEY_START_PIN, KEY_SELECT_PIN};
    bool prevKeyState[KEY_COUNT];
public:
    KeyBoard();
    ~KeyBoard();

    void checkKeyState(Screen *screen);
};

#endif