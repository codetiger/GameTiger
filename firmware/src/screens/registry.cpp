#include "screens/registry.h"

#include "screens/aboutscreen.h"
#include "screens/g2048screen.h"
#include "screens/gameboyscreen.h"
#include "screens/minescreen.h"
#include "screens/pa2screen.h"
#include "screens/settingsscreen.h"
#include "screens/snakescreen.h"
#include "screens/tetrisscreen.h"
#include "screens/ticscreen.h"

template <class T>
static Screen *create(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option) {
    return new T(rcb, hscb, highscore, option);
}

const ScreenInfo screenRegistry[] = {
    {SNAKESCREEN, "Snake", 0, create<SnakeScreen>, 0, {}},
    {GAMEBOYSCREEN, "Game Boy", 1, create<GameBoyScreen>, 1, {"Matrix Rain"}},
    {G2048SCREEN, "2048", 2, create<G2048Screen>, 0, {}},
    {TETRISSCREEN, "Tetris", 3, create<TetrisScreen>, 3, {"Easy", "Medium", "Hard"}},
    {MINESCREEN, "Minesweeper", 4, create<MineScreen>, 3, {"Easy", "Medium", "Hard"}},
    {TICSCREEN, "Tic Tac Toe", 5, create<TicScreen>, 3, {"Easy", "Medium", "Hard"}},
    {PA2SCREEN, "Ninja Frog", 6, create<PixelAdventureScreen>, 2, {"Level 01", "Level 02"}},
    {SETTINGSSCREEN, "Settings", 7, create<SettingsScreen>, 0, {}},
    {ABOUTSCREEN, "About", 8, create<AboutScreen>, 0, {}},
};

const uint8_t screenCount = sizeof(screenRegistry) / sizeof(screenRegistry[0]);

int8_t findScreen(uint8_t screenId) {
    for (uint8_t i = 0; i < screenCount; i++)
        if(screenRegistry[i].id == screenId)
            return i;
    return -1;
}
