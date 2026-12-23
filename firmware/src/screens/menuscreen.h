#pragma once

#include "engine/screen.h"
#include "engine/tilemap.h"

class MenuScreen : public Screen
{
private:
    uint8_t selectedMenuItem, currentMenuItem, animationCounter;
    uint8_t currentOptionItem;
    bool isAnimating = false;
    const uint8_t menuItemGap = 160;
    TileMap *bgLayer;

public:
    MenuScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint8_t selectedItem, uint8_t option);
    ~MenuScreen();

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
};
