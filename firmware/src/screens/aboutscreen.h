#pragma once

#include "engine/common.h"
#include "engine/screen.h"

class AboutScreen : public Screen
{
private:
    // Where the text starts, from the top of the screen. It moves up, and starts again
    // from the bottom.
    int16_t textTop;
    uint16_t scrollTime = 0;

    // A title, followed by lines of text
    static constexpr int SECTIONS = 7, LINES = 6;
    static constexpr const char *aboutText[SECTIONS][LINES] = {
        {"GameTiger", "Retro style game console built using RPi Pico"},
        {"Design", "Harishankar Narayanan"},
        {"Programmer", "Harishankar Narayanan"},
        {"Quality", "Mithila Muralidharan", "Naethraa H M", "Prajan H M"},
        {"Hardware", "Raspberry Pi Pico", "Waveshare 2 inch LCD display module", "Pimoroni LiPo SHIM for Pico", "Witty Fox LiIon Battery"},
        {"Made with", "MicroPython", "Walnut-CGB and Peanut-GB", "FatFs", "Fonts: Nunito, Press Start 2P"},
        {"Thank You", "Remember that you are not alone", "There are others going through the same thing", "By Adam Levine"},
    };

    static int getTextHeight();
    void scroll(int distance);

public:
    AboutScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
    void keyDown(uint8_t key);
};
