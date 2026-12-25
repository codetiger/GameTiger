#include "screens/registry.h"

#include "python/scripts.h"
#include "screens/aboutscreen.h"
#include "screens/cardgame.h"
#include "screens/g2048screen.h"
#include "screens/minescreen.h"
#include "screens/pa2screen.h"
#include "screens/pythonscreen.h"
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

template <const CardGameKind &KIND>
static Screen *createCardList(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option) {
    return new RomListScreen(KIND, rcb, hscb, highscore, option);
}

template <ScreenEnum ID, const uint8_t *SCRIPT, const uint8_t *END>
static Screen *createScript(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option) {
    return new PythonScreen(ID, rcb, hscb, highscore, option, SCRIPT, END - SCRIPT);
}

const ScreenInfo screenRegistry[] = {
    {PYTHONSCREEN, "Python", "Play or create", 9, createCardList<pythonGames>, 0, {}},
    {DOOMSCREEN, "Doom", "", 10, NULL, 0, {}},
    {GAMEBOYSCREEN, "Game Boy", "From SD card", 1, createCardList<gameBoyGames>, 0, {}},
    {NESSCREEN, "NES", "", 11, NULL, 0, {}},
    {SETTINGSSCREEN, "Settings", "Sound, USB", 7, create<SettingsScreen>, 0, {}},
    {ABOUTSCREEN, "About", "Who made this", 8, create<AboutScreen>, 0, {}},
    // Built-in games. The levels of scripts are the ones in their first lines.
    {BLOCKSSCREEN, "Blocks", "", 3, createScript<BLOCKSSCREEN, blocksScript, blocksScriptEnd>, 3, {"Easy", "Normal", "Hard"}, true},
    {GARDENSNAKESCREEN, "Garden Snake", "", 0, createScript<GARDENSNAKESCREEN, gardenSnakeScript, gardenSnakeScriptEnd>, 3, {"Meadow", "Fence", "Maze"}, true},
    {SLIDE2048SCREEN, "2048", "", 2, createScript<SLIDE2048SCREEN, slide2048Script, slide2048ScriptEnd>, 0, {}, true},
    {MINESWEEPERSCREEN, "Minesweeper", "", 4, createScript<MINESWEEPERSCREEN, minesweeperScript, minesweeperScriptEnd>, 3, {"Easy", "Medium", "Hard"}, true},
    {TICTACTOESCREEN, "Tic Tac Toe", "", 5, createScript<TICTACTOESCREEN, ticTacToeScript, ticTacToeScriptEnd>, 4, {"Easy", "Normal", "Hard", "2 players"}, true},
    // Will go once their new versions are good enough
    {G2048SCREEN, "Old 2048", "", 2, createGame<G2048Screen, G2048SCREEN>, 0, {}},
    {MINESCREEN, "Old Minesweeper", "", 4, createGame<MineScreen, MINESCREEN>, 3, {"Easy", "Medium", "Hard"}},
    {PA2SCREEN, "Ninja Frog", "", 6, createGame<PixelAdventureScreen, PA2SCREEN>, 2, {"Level 1", "Level 2"}},
    {SNAKESCREEN, "Old Snake", "", 0, createGame<SnakeScreen, SNAKESCREEN>, 0, {}},
    {TETRISSCREEN, "Old Tetris", "", 3, createGame<TetrisScreen, TETRISSCREEN>, 3, {"Easy", "Medium", "Hard"}},
    {TICSCREEN, "Old Tic Tac Toe", "", 5, createGame<TicScreen, TICSCREEN>, 3, {"Easy", "Medium", "Hard"}},
};

const uint8_t screenCount = sizeof(screenRegistry) / sizeof(screenRegistry[0]);
const uint8_t homeScreenCount = 6;

int8_t findScreen(uint8_t screenId) {
    for (uint8_t i = 0; i < screenCount; i++)
        if(screenRegistry[i].id == screenId)
            return i;
    return -1;
}
