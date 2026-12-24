#include "screens/registry.h"

#include "screens/aboutscreen.h"
#include "screens/g2048screen.h"
#include "screens/gameboyscreen.h"
#include "screens/minescreen.h"
#include "screens/pa2screen.h"
#include "screens/romlistscreen.h"
#include "screens/settingsscreen.h"
#include "screens/snakescreen.h"
#include "screens/tetrisscreen.h"
#include "screens/ticscreen.h"

template <class T>
static Screen *create(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option) {
    return new T(rcb, hscb, highscore, option);
}

template <class T, ScreenEnum ID>
static Screen *createGame(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option) {
    T *game = new T({ID, rcb, hscb, highscore, option});
    game->begin();
    return game;
}

// The first option lists the games on the SD card, the others are built in
static Screen *createGameBoy(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option) {
    if(option <= 1)
        return new RomListScreen(rcb, hscb, highscore, option);
    return new GameBoyScreen(rcb, hscb, highscore, option);
}

const ScreenInfo screenRegistry[] = {
    {SNAKESCREEN, "Snake", 0, createGame<SnakeScreen, SNAKESCREEN>, 0, {}},
    {GAMEBOYSCREEN, "Game Boy", 1, createGameBoy, 3, {"SD card", "Matrix Rain", "Color Test"}},
    {G2048SCREEN, "2048", 2, createGame<G2048Screen, G2048SCREEN>, 0, {}},
    {TETRISSCREEN, "Tetris", 3, createGame<TetrisScreen, TETRISSCREEN>, 3, {"Easy", "Medium", "Hard"}},
    {MINESCREEN, "Minesweeper", 4, createGame<MineScreen, MINESCREEN>, 3, {"Easy", "Medium", "Hard"}},
    {TICSCREEN, "Tic Tac Toe", 5, createGame<TicScreen, TICSCREEN>, 3, {"Easy", "Medium", "Hard"}},
    {PA2SCREEN, "Ninja Frog", 6, createGame<PixelAdventureScreen, PA2SCREEN>, 2, {"Level 01", "Level 02"}},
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
