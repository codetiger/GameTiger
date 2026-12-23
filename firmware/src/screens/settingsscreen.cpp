#include "screens/settingsscreen.h"

#include <stdio.h>

#include "drivers/battery.h"
#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "engine/highscores.h"

SettingsScreen::SettingsScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::SETTINGSSCREEN, rcb, hscb, option) {
    printf("[SettingsScreen] loading...\n");
    this->scroll = 0;
    this->resetState = IDLE;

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

    const char *title = "Settings";
    alphanumfont.drawText(display, title, Vec2((DISPLAY_WIDTH - alphanumfont.getTextWidth(title, 2))/2, 28), 255, 2);

    Battery &battery = Battery::instance();
    char text[32];
    snprintf(text, sizeof(text), "%.2f V", battery.getVoltage());
    this->drawRow(display, 84, "Battery", battery.isAttached() ? text : "Not attached");
    this->drawRow(display, 108, "Power", battery.isCharging() ? "USB charging" : battery.isUsbConnected() ? "USB" : "Battery");
    this->drawRow(display, 132, "Version", GAMETIGER_VERSION);

    const char *resetText[] = {"Press A to reset high scores", "Press A again to erase all scores", "High scores erased"};
    const char *reset = resetText[this->resetState];
    alphanumfont.drawText(display, reset, Vec2((DISPLAY_WIDTH - alphanumfont.getTextWidth(reset))/2, 176));
    const char *back = "Press Select to go back";
    alphanumfont.drawText(display, back, Vec2((DISPLAY_WIDTH - alphanumfont.getTextWidth(back))/2, 204));
}

void SettingsScreen::drawRow(Display *display, int16_t y, const char *label, const char *value) {
    alphanumfont.drawText(display, label, Vec2(24, y));
    alphanumfont.drawText(display, value, Vec2(DISPLAY_WIDTH - 24 - alphanumfont.getTextWidth(value), y));
}

void SettingsScreen::keyPressed(uint8_t key) {
    if(key == KEY_SELECT)
        this->returnCallBack(this->screenId, this->option);
    else if(key == KEY_A && this->resetState == CONFIRM) {
        resetHighScores();
        this->resetState = DONE;
    } else if(key == KEY_A && this->resetState == IDLE)
        this->resetState = CONFIRM;
    else
        this->resetState = IDLE;
}
