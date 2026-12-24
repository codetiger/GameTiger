#pragma once

#include "engine/common.h"
#include "engine/savedata.h"
#include "engine/screen.h"
#include "engine/storage.h"
#include "engine/tilemap.h"

class SettingsScreen : public Screen
{
private:
    TileMap *bgLayer;
    enum {IDLE, CONFIRM, DONE} resetState;
    // Rows that can be changed
    enum {VOLUME, MUSIC, RESET, ROW_COUNT};
    int selectedRow;
    Settings settings;
    StorageStatus storageStatus;

    void drawRow(Display *display, int16_t y, const char *label, const char *value, bool selected = false);
    void changeRow(int direction);
public:
    SettingsScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~SettingsScreen();

    void update(uint16_t deltaTimeMS) {}
    void draw(Display *display);
    void keyPressed(uint8_t key);
};
