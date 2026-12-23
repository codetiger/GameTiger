#include "screens/settingsscreen.h"

#include <stdio.h>

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"

SettingsScreen::SettingsScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::SETTINGSSCREEN, rcb, hscb, option) {
    printf("[SettingsScreen] loading...\n");
    this->scroll = 0;

    uint16_t tileWidth = 32, tileHeight = 16;
    uint8_t xCount = (DISPLAY_WIDTH / tileWidth);
    uint8_t yCount = (DISPLAY_HEIGHT / tileHeight);
    this->bgLayer = createCheckerboard(xCount, yCount, tileWidth, tileHeight, Color(211, 156, 180), Color(198, 151, 178));

    printf("[SettingsScreen] Done\n");
}

SettingsScreen::~SettingsScreen() {
    delete this->bgLayer;
}

void SettingsScreen::update(uint16_t deltaTimeMS) {
    uint16_t timeDiff = getTimeDiffMS(this->lastUpdate);
    if(timeDiff > 20) {
        this->scroll++;
        if(this->scroll >= 800)
            this->scroll = 0;
        this->lastUpdate = getTime();
    }
}

void SettingsScreen::draw(Display *display) {
    display->clear(BLACKCOLOR);
    this->bgLayer->draw(display, 0, 0);    
}

void SettingsScreen::keyPressed(uint8_t key) {
    if(key == KEY_SELECT)
        this->returnCallBack(this->screenId, this->option);
}
