#ifndef _GAME_TIGER_SCREEN_H
#define _GAME_TIGER_SCREEN_H

#include <stdint.h>

#include "drivers/display.h"

// Values index the high scores saved in flash, so only add new ones at the end
enum ScreenEnum { SPLASHSCREEN, MENUSCREEN, SNAKESCREEN, GAMEBOYSCREEN, G2048SCREEN, TETRISSCREEN, MINESCREEN, TICSCREEN, PA2SCREEN, SETTINGSSCREEN, ABOUTSCREEN, PYTHONSCREEN, DOOMSCREEN, NESSCREEN, BLOCKSSCREEN, GARDENSNAKESCREEN, SLIDE2048SCREEN, MINESWEEPERSCREEN, TICTACTOESCREEN };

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

    virtual ~Screen() {}

    const uint8_t screenId;
};

#endif
