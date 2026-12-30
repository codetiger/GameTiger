#ifndef _GAME_TIGER_SCREEN_H
#define _GAME_TIGER_SCREEN_H

#include <stdint.h>

#include "drivers/display.h"

// The numbers index the high scores saved in flash, so never change them. 2 and 4 to 8
// belonged to games of older firmware, whose scores can still be there. Doom and the PC
// emulator are now programs on the card, which all use APPSCREEN.
enum ScreenEnum {
    SPLASHSCREEN = 0,
    MENUSCREEN = 1,
    GAMEBOYSCREEN = 3,
    SETTINGSSCREEN = 9,
    ABOUTSCREEN,
    PYTHONSCREEN,
    DOOMSCREEN,
    NESSCREEN,
    BLOCKSSCREEN,
    GARDENSNAKESCREEN,
    SLIDE2048SCREEN,
    MINESWEEPERSCREEN,
    TICTACTOESCREEN,
    NINJAFROGSCREEN,
    VIDEOSCREEN,
    X86SCREEN,
    APPSCREEN,
};

using ReturnCallback = void (*)(int8_t menu, uint8_t option);
using HighScoreCallback = void (*)(uint32_t highscore);

class Screen {
protected:
    ReturnCallback returnCallBack;
    HighScoreCallback highScoreCallBack;
    uint8_t option;

    Screen(ScreenEnum id, ReturnCallback rcb, HighScoreCallback hscb, uint8_t option)
        : returnCallBack(rcb), highScoreCallBack(hscb), option(option), screenId(id) {}
public:
    virtual void update(uint16_t deltaTimeMS) = 0;
    virtual void draw(Display *display) = 0;
    virtual void keyPressed(uint8_t key) = 0;
    virtual void keyReleased(uint8_t key) {}
    virtual void keyDown(uint8_t key) {}
    // Whether it needs the whole screen for itself, without the battery icon
    virtual bool isFullScreen() const { return false; }

    virtual ~Screen() {}

    const uint8_t screenId;
};

#endif
