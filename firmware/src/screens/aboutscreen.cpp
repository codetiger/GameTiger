#include "screens/aboutscreen.h"

#include <stdio.h>

#include "drivers/keyboard.h"
#include "engine/common.h"
#include "engine/text.h"

AboutScreen::AboutScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::ABOUTSCREEN, rcb, hscb, option) {
    printf("[AboutScreen] loading...\n");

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
    // Moves by one pixel every 33 ms
    this->scrollTime += deltaTimeMS;
    this->scroll = (this->scroll + this->scrollTime / 33) % 1000;
    this->scrollTime %= 33;
}

void AboutScreen::draw(Display *display) {
    this->bgLayer->draw(display, 0, 0);

    int y = DISPLAY_HEIGHT - this->scroll;
    for (auto &section : aboutText) {
        drawTextCentered(display, section[0], y, 2);
        y += 36;
        for (int i = 1; i < LINES && section[i] != NULL; i++) {
            drawTextCentered(display, section[i], y);
            y += 24;
        }
        y += 48;
    }
}

void AboutScreen::keyPressed(uint8_t key) {
    if(key == KEY_SELECT)
        this->returnCallBack(this->screenId, this->option);
}
