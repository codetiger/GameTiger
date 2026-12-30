#ifndef _GAME_TIGER_REGISTRY_H
#define _GAME_TIGER_REGISTRY_H

#include <stdint.h>

#include "engine/screen.h"

#define MAX_SCREEN_OPTIONS 6
// Instead of an option, lets a list of games start the one that was played last. The
// numbers below it are for its other levels.
#define START_LAST_GAME 255
#define FIRST_LAST_GAME (START_LAST_GAME - MAX_SCREEN_OPTIONS + 1)

using ScreenFactory = Screen *(*)(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option);

struct ScreenInfo {
    ScreenEnum id;
    const char *name;
    const char *text; // Shown below the name on the home screen
    uint8_t icon; // Index in menuItemFrames
    ScreenFactory create; // NULL if it does not work yet
    uint8_t optionCount;
    const char *options[MAX_SCREEN_OPTIONS]; // The screen receives the 1-based index of the selected option
    // A game in Python. The list hides it if the card has one with the same name, so
    // that players can change it.
    bool isScript = false;
    uint32_t accent = 0x4c5cb4; // Color of the home screen behind the icon
};

// First the entries of the home screen, and then the games that are built in. Those
// are in the list of Python games.
extern const ScreenInfo screenRegistry[];
extern const uint8_t screenCount, homeScreenCount;
#define MAX_HOME_SCREENS 8 // At least homeScreenCount

// Returns the position of a screen in the registry, or -1 if it is not there
int8_t findScreen(uint8_t screenId);

#endif
