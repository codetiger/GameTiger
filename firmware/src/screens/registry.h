#ifndef _GAME_TIGER_REGISTRY_H
#define _GAME_TIGER_REGISTRY_H

#include <stdint.h>

#include "engine/screen.h"

#define MAX_SCREEN_OPTIONS 6

using ScreenFactory = Screen *(*)(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option);

struct ScreenInfo {
    ScreenEnum id;
    const char *name;
    uint8_t icon; // Index in menuItemFrames
    ScreenFactory create;
    uint8_t optionCount;
    const char *options[MAX_SCREEN_OPTIONS]; // The screen receives the 1-based index of the selected option
};

// Screens reachable from the menu, in menu order
extern const ScreenInfo screenRegistry[];
extern const uint8_t screenCount;

// Returns the menu position of a screen, or -1 if it is not in the menu
int8_t findScreen(uint8_t screenId);

#endif
