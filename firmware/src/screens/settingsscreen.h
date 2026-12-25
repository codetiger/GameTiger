#pragma once

#include "engine/common.h"
#include "engine/savedata.h"
#include "engine/screen.h"
#include "engine/storage.h"
#include "screens/usbscreen.h"

class SettingsScreen : public Screen
{
private:
    enum {IDLE, CONFIRM, DONE} resetState;
    // Rows that can be changed
    enum {VOLUME, MUSIC, USB_STORAGE, RESET, ROW_COUNT};
    int selectedRow;
    Settings settings;
    StorageStatus storageStatus;
    UsbScreen *usbScreen = NULL; // While it is open

    void drawRow(Display *display, int row, const char *label, const char *value);
    void drawInfo(Display *display, int index, const char *label, const char *value);
    void changeRow(int direction);
public:
    SettingsScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~SettingsScreen();

    void update(uint16_t deltaTimeMS) {}
    void draw(Display *display);
    void keyPressed(uint8_t key);
};
