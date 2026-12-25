#ifndef _GAME_TIGER_KEYBOARD_H
#define _GAME_TIGER_KEYBOARD_H

#include <stdint.h>

#include "board_config.h"
#include "engine/common.h"
#include "engine/screen.h"

#define KEY_UP 0
#define KEY_DOWN 1
#define KEY_LEFT 2
#define KEY_RIGHT 3
#define KEY_A 4
#define KEY_B 5
#define KEY_START 6
#define KEY_SELECT 7
#define KEY_COUNT 8

// Time between keyDown calls while a key is held, independent of the frame rate
#define KEY_REPEAT_MS 24

// Single letter names for logging, indexed by key id
const char KEY_NAMES[KEY_COUNT] = {'U', 'D', 'L', 'R', 'A', 'B', 'S', 'E'};

// Reads the key itself, for code that keeps the others from running
bool isKeyDown(uint8_t key);

class KeyBoard
{
private:
    bool prevKeyState[KEY_COUNT];
    timetype lastRepeat;
public:
    KeyBoard();
    ~KeyBoard();

    void checkKeyState(Screen *screen);
};

#endif
