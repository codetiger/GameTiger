#pragma once

#include "engine/common.h"
#include "engine/screen.h"
#include "engine/tilemap.h"

class SettingsScreen : public Screen
{
private:
    uint16_t scroll;
    timetype lastUpdate;    
    TileMap *bgLayer;
    
public:
    SettingsScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~SettingsScreen();

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
};
