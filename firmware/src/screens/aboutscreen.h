#pragma once

#include "engine/common.h"
#include "engine/screen.h"
#include "engine/tilemap.h"

class AboutScreen : public Screen
{
private:
    uint16_t scroll = 0, scrollTime = 0;
    TileMap *bgLayer;

    // A title, followed by lines of text
    static constexpr int SECTIONS = 6, LINES = 5;
    static constexpr const char *aboutText[SECTIONS][LINES] = {
        {"GameTiger", "Retro style game console built using RPi Pico"},
        {"Design", "Harishankar Narayanan"},
        {"Programmer", "Harishankar Narayanan"},
        {"Quality", "Mithila Muralidharan", "Naethraa H M", "Prajan H M"},
        {"Hardware", "Raspberry Pi Pico", "Waveshare 2 inch LCD display module", "Pimoroni LiPo SHIM for Pico", "Witty Fox LiIon Battery"},
        {"Thank You", "Remember that you are not alone", "There are others going through the same thing", "By Adam Levine"},
    };

public:
    AboutScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~AboutScreen();

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
};
