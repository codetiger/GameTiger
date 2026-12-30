#pragma once

// Replaces screens/registry.cpp
static Screen *createNothing(ReturnCallback, HighScoreCallback, uint32_t, uint8_t) { return NULL; }
const ScreenInfo screenRegistry[] = {
    {PYTHONSCREEN, "Python", "Play or create", 9, createNothing, 0, {}},
    {GAMEBOYSCREEN, "Game Boy", "From SD card", 1, createNothing, 0, {}},
    {APPSCREEN, "Programs", "From SD card", 0, createNothing, 0, {}},
    {SLIDE2048SCREEN, "2048", "", 2, createNothing, 0, {}},
    {BLOCKSSCREEN, "Blocks", "", 3, createNothing, 3, {"Easy", "Normal", "Hard"}, true},
    {MINESWEEPERSCREEN, "Tetris", "", 3, createNothing, 3, {"Easy", "Medium", "Hard"}},
};
const uint8_t screenCount = 6, homeScreenCount = 3;
int8_t findScreen(uint8_t screenId) {
    for (uint8_t i = 0; i < screenCount; i++)
        if(screenRegistry[i].id == screenId)
            return i;
    return -1;
}
