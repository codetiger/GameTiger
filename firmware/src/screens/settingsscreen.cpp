#include "screens/settingsscreen.h"

#include <stdio.h>
#include <algorithm>

#include "drivers/battery.h"
#include "drivers/keyboard.h"
#include "engine/common.h"
#include "engine/savedata.h"
#include "engine/sound.h"
#include "engine/theme.h"

#define ROW_HEIGHT 26
#define INFO_TOP 136
#define INFO_WIDTH 138 // Of one value

SettingsScreen::SettingsScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::SETTINGSSCREEN, rcb, hscb, option) {
    printf("[SettingsScreen] loading...\n");
    this->resetState = IDLE;
    this->selectedRow = VOLUME;
    this->settings = getSettings();
    this->storageStatus = openStorage();
    printf("[SettingsScreen] Done\n");
}

SettingsScreen::~SettingsScreen() {
    delete this->usbScreen;
}

void SettingsScreen::draw(Display *display) {
    if(this->usbScreen != NULL) {
        this->usbScreen->draw(display);
        return;
    }

    drawTitle(display, "Settings");
    const char *resetText[] = {"", "Erase all?", "Erased"};
    this->drawRow(display, VOLUME, "Volume", "");
    const int WIDTH = 100, left = DISPLAY_WIDTH - 20 - WIDTH, middle = CONTENT_TOP + ROW_HEIGHT / 2;
    const bool isSelected = this->selectedRow == VOLUME;
    const int filled = (WIDTH - 12) * this->settings.volume / MAX_VOLUME;
    fillRoundRect(display, Rect2(left, middle - 3, WIDTH, 6), 3, isSelected ? Color(196, 138, 30) : THEME_PANEL);
    fillRoundRect(display, Rect2(left, middle - 3, filled + 6, 6), 3, isSelected ? THEME_INK : THEME_HIGHLIGHT);
    fillRoundRect(display, Rect2(left + filled, middle - 6, 12, 12), 6, isSelected ? THEME_INK : THEME_TEXT);
    this->drawRow(display, MUSIC, "Music", this->settings.music ? "On" : "Off");
    this->drawRow(display, USB_STORAGE, "USB storage", "");
    this->drawRow(display, RESET, "Reset high scores", resetText[this->resetState]);

    drawPanel(display, Rect2(8, INFO_TOP, DISPLAY_WIDTH - 16, 82), 9, false);
    Battery &battery = Battery::instance();
    char text[32];
    snprintf(text, sizeof(text), "%.2f V", battery.getVoltage());
    this->drawInfo(display, 0, "Battery", battery.isAttached() ? text : "Not attached");
    this->drawInfo(display, 1, "Power", battery.isCharging() ? "USB, charging" : battery.isUsbConnected() ? "USB" : "Battery");
    const char *storageText[] = {"Not found", "Not FAT32", "Read error", text};
    uint32_t size = getStorageSize();
    snprintf(text, sizeof(text), "%lu.%lu GB", (unsigned long)size / 10, (unsigned long)size % 10);
    this->drawInfo(display, 2, "SD card", storageText[this->storageStatus]);
    this->drawInfo(display, 3, "Version", GAMETIGER_VERSION);

    if(this->selectedRow == VOLUME)
        drawKeyHints(display, {{"Left / Right", "Change"}, {"B", "Back"}});
    else if(this->selectedRow == MUSIC)
        drawKeyHints(display, {{"A", "Change"}, {"B", "Back"}});
    else if(this->selectedRow == USB_STORAGE)
        drawKeyHints(display, {{"A", "Open"}, {"B", "Back"}});
    else if(this->resetState == CONFIRM)
        drawKeyHints(display, {{"A", "Erase"}, {"B", "Cancel"}});
    else
        drawKeyHints(display, {{"A", this->resetState == DONE ? "OK" : "Reset"}, {"B", "Back"}});
}

void SettingsScreen::drawRow(Display *display, int row, const char *label, const char *value) {
    const bool isSelected = row == this->selectedRow;
    const int y = CONTENT_TOP + row * ROW_HEIGHT;
    if(isSelected)
        drawPanel(display, Rect2(8, y, DISPLAY_WIDTH - 16, ROW_HEIGHT), 7, true);
    drawText(display, normalFont, label, 18, y + 1, isSelected ? THEME_INK : THEME_DIM);
    drawText(display, normalFont, value, DISPLAY_WIDTH - 20, y + 1, isSelected ? THEME_INK : THEME_HIGHLIGHT, Align::RIGHT);
}

// Two columns with two values each
void SettingsScreen::drawInfo(Display *display, int index, const char *label, const char *value) {
    const int x = 18 + index % 2 * 146, y = INFO_TOP + 1 + index / 2 * 38;
    drawText(display, smallFont, label, x, y, THEME_DIM);
    if(getTextWidth(normalFont, value) <= INFO_WIDTH)
        drawText(display, normalFont, value, x, y + 15, THEME_TEXT);
    else
        drawFittedText(display, smallFont, value, x, y + 18, THEME_TEXT, INFO_WIDTH);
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
    if(this->usbScreen != NULL) {
        if(this->usbScreen->keyPressed(key)) {
            delete this->usbScreen;
            this->usbScreen = NULL;
            this->storageStatus = openStorage(); // The computer may have changed it
        }
        return;
    }
    if(key == KEY_A && this->selectedRow == USB_STORAGE) {
        this->resetState = IDLE;
        saveSettings(this->settings);
        playSound(SOUND_SELECT);
        this->usbScreen = new UsbScreen();
        return;
    }
    if(key == KEY_A && this->selectedRow == RESET) {
        if(this->resetState == CONFIRM)
            resetHighScores();
        this->resetState = this->resetState == IDLE ? CONFIRM : this->resetState == CONFIRM ? DONE : IDLE;
        playSound(SOUND_CLICK);
        return;
    }
    // Only cancels, so that it is clear that nothing was erased
    const bool isCancelled = this->resetState == CONFIRM && key == KEY_B;
    this->resetState = IDLE;
    if(isCancelled) {
        playSound(SOUND_CLICK);
        return;
    }

    if(key == KEY_SELECT || key == KEY_B || key == KEY_UP || key == KEY_DOWN) {
        // Not on every change, as this writes to the flash
        saveSettings(this->settings);
        playSound(SOUND_CLICK);
    }
    if(key == KEY_SELECT || key == KEY_B)
        this->returnCallBack(this->screenId, this->option);
    else if(key == KEY_UP)
        this->selectedRow = std::max(this->selectedRow - 1, 0);
    else if(key == KEY_DOWN)
        this->selectedRow = std::min(this->selectedRow + 1, ROW_COUNT - 1);
    else if(this->selectedRow <= MUSIC && (key == KEY_LEFT || key == KEY_RIGHT))
        this->changeRow(key == KEY_LEFT ? -1 : 1);
    else if(this->selectedRow == MUSIC && key == KEY_A)
        this->changeRow(1);
}
