#pragma once

#include "engine/screen.h"

class SplashScreen : public Screen
{
private:
    uint16_t time = 0;
public:
    SplashScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
};
