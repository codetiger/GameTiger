#pragma once

#include "engine/common.h"
#include "engine/level.h"
#include "engine/screen.h"

class PixelAdventureScreen : public Screen
{
private:
    GameState gameState;
    Level *level;

    void loadLevel(uint8_t level);
public:
    PixelAdventureScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~PixelAdventureScreen();

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
    void keyReleased(uint8_t key);
    void keyDown(uint8_t key);
};
