#include "screens/settingsscreen.h"

#include <stdio.h>
#include <algorithm>

#include "drivers/battery.h"
#include "drivers/keyboard.h"
#include "engine/common.h"
#include "engine/savedata.h"
#include "engine/sound.h"
#include "engine/text.h"

SettingsScreen::SettingsScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::SETTINGSSCREEN, rcb, hscb, option) {
    printf("[SettingsScreen] loading...\n");
    this->scroll = 0;
    this->resetState = IDLE;
    this->selectedRow = VOLUME;
    this->settings = getSettings();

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

    drawTextCentered(display, "Settings", 14, 2);

    const char *resetText[] = {"Press A", "Press A again", "Erased"};
    this->drawRow(display, 52, "Volume", "", this->selectedRow == VOLUME);
    for (int i = 0; i < MAX_VOLUME; i++) {
        // One bar for each step, getting higher
        int height = 3 + i;
        Color color = i < this->settings.volume ? WHITECOLOR : Color(130, 96, 112);
        display->fillRect(Rect2(DISPLAY_WIDTH - 24 - (MAX_VOLUME - i) * 8, 64 - height, 6, height), color);
    }
    this->drawRow(display, 76, "Music", this->settings.music ? "On" : "Off", this->selectedRow == MUSIC);
    this->drawRow(display, 100, "Reset high scores", resetText[this->resetState], this->selectedRow == RESET);

    Battery &battery = Battery::instance();
    char text[32];
    snprintf(text, sizeof(text), "%.2f V", battery.getVoltage());
    this->drawRow(display, 132, "Battery", battery.isAttached() ? text : "Not attached");
    this->drawRow(display, 156, "Power", battery.isCharging() ? "USB charging" : battery.isUsbConnected() ? "USB" : "Battery");
    this->drawRow(display, 180, "Version", GAMETIGER_VERSION);

    drawTextCentered(display, "Press Select to go back", 212);
}

void SettingsScreen::drawRow(Display *display, int16_t y, const char *label, const char *value, bool selected) {
    if(selected)
        display->fillRect(Rect2(16, y - 5, DISPLAY_WIDTH - 32, 22), BLACKCOLOR, 110);
    drawText(display, label, 24, y);
    drawText(display, value, DISPLAY_WIDTH - 24, y, Align::RIGHT);
}

void SettingsScreen::changeRow(int direction) {
    if(this->selectedRow == VOLUME) {
        this->settings.volume = std::max(std::min(this->settings.volume + direction, MAX_VOLUME), 0);
        setVolume(this->settings.volume);
    } else if(this->selectedRow == MUSIC) {
        this->settings.music = !this->settings.music;
        setMusicEnabled(this->settings.music);
    }
    playSound(SOUND_PICKUP);
}

void SettingsScreen::keyPressed(uint8_t key) {
    if(key == KEY_A && this->selectedRow == RESET) {
        if(this->resetState == CONFIRM)
            resetHighScores();
        this->resetState = this->resetState == IDLE ? CONFIRM : this->resetState == CONFIRM ? DONE : IDLE;
        playSound(SOUND_CLICK);
        return;
    }
    this->resetState = IDLE;

    if(key == KEY_SELECT || key == KEY_UP || key == KEY_DOWN) {
        // Not on every change, as this writes to the flash
        saveSettings(this->settings);
        playSound(SOUND_CLICK);
    }
    if(key == KEY_SELECT)
        this->returnCallBack(this->screenId, this->option);
    else if(key == KEY_UP)
        this->selectedRow = std::max(this->selectedRow - 1, 0);
    else if(key == KEY_DOWN)
        this->selectedRow = std::min(this->selectedRow + 1, ROW_COUNT - 1);
    else if(this->selectedRow != RESET && (key == KEY_LEFT || key == KEY_RIGHT))
        this->changeRow(key == KEY_LEFT ? -1 : 1);
    else if(this->selectedRow == MUSIC && key == KEY_A)
        this->changeRow(1);
}
