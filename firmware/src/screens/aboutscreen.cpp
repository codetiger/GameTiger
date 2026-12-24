#include "screens/aboutscreen.h"

#include <stdio.h>

#include "drivers/keyboard.h"
#include "engine/common.h"
#include "engine/text.h"

AboutScreen::AboutScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::ABOUTSCREEN, rcb, hscb, option) {
    printf("[AboutScreen] loading...\n");
    this->scroll = 0;

    uint16_t tileWidth = 40, tileHeight = 48;
    uint8_t xCount = (DISPLAY_WIDTH / tileWidth);
    uint8_t yCount = (DISPLAY_HEIGHT / tileHeight);
    this->bgLayer = createCheckerboard(xCount, yCount, tileWidth, tileHeight, Color(143, 196, 134), Color(130, 188, 132));
    printf("[AboutScreen] Done\n");
}

AboutScreen::~AboutScreen() {
    delete this->bgLayer;
}

void AboutScreen::update(uint16_t deltaTimeMS) {
    uint16_t timeDiff = getTimeDiffMS(this->lastUpdate);
    if(timeDiff > 20) {
        this->scroll++;
        if(this->scroll >= 1000)
            this->scroll = 0;
        this->lastUpdate = getTime();
    }
}

void AboutScreen::draw(Display *display) {
    this->bgLayer->draw(display, 0, 0);

    int16_t y = DISPLAY_HEIGHT;
    for (int i = 0; i < 10; i++) {
        std::string title = aboutText[i][0];
        drawTextCentered(display, title, y - scroll, 2);
        y += 36;
        for (int j = 1; j < 5; j++) {
            std::string text = aboutText[i][j];
            if(text.length() > 0) {
                drawTextCentered(display, text, y - scroll);
                y += 24;
            }
        }
        y += 48;
    }
}

void AboutScreen::keyPressed(uint8_t key) {
    if(key == KEY_SELECT)
        this->returnCallBack(this->screenId, this->option);
}
