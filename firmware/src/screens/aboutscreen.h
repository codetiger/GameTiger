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
    // Lines of up to 304 pixels keep the larger font. THIRD_PARTY.md has the licenses.
    static constexpr int SECTIONS = 10, LINES = 5;
    static constexpr const char *aboutText[SECTIONS][LINES] = {
        {"GameTiger", "Open source handheld game console"},
        {"Design and code", "Harishankar Narayanan"},
        {"Testing", "Mithila Muralidharan", "Naethraa H M", "Prajan H M"},
        {"Hardware", "Custom RP2040 board, 8 MB flash", "2 inch LCD, 320 x 240", "microSD card, speaker, USB-C", "Li-ion battery with charger"},
        {"Game Boy", "Walnut-CGB by Mr. Paul", "Peanut-GB by Mahyar Koshkouei", "SameBoy by Lior Halphon"},
        {"Software", "Raspberry Pi Pico SDK, TinyUSB", "MicroPython by Damien P. George", "FatFs by ChaN"},
        {"Art and fonts", "Ninja Frog: Pixel Frog", "Nunito, Press Start 2P"},
        {"Doom", "A separate program", "rp2040-doom by Graham Sanderson", "Doom by id Software"},
        {"Open source", "MIT License", "github.com/codetiger/GameTiger"},
        {"Thank You", "Remember that you are not alone"},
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
