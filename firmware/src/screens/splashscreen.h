#pragma once

#include "engine/screen.h"
#include "engine/tilemap.h"

class SplashScreen : public Screen
{
private:
    int8_t tileMoveX = 0;
    int8_t tileMoveY = 0;
    uint8_t imageAlpha = 0;
    uint16_t totalDuration, accDeltaTimeMS;
    TileMap *bgLayer;
public:
    SplashScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~SplashScreen();

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
};
