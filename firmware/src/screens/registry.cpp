#include "screens/registry.h"

#include "python/scripts.h"
#include "screens/aboutscreen.h"
#include "screens/cardgame.h"
#include "screens/pythonscreen.h"
#include "screens/romlistscreen.h"
#include "screens/settingsscreen.h"

template <class T>
static Screen *create(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option) {
    return new T(rcb, hscb, highscore, option);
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
    {PYTHONSCREEN, "Python", "Play or create", 9, createCardList<pythonGames>, 0, {}, false, 0x4c66d8},
    {DOOMSCREEN, "Doom", "From SD card", 10, createCardList<doomGames>, 0, {}, false, 0xc83a1c},
    {X86SCREEN, "386 Emulator", "Disks from SD card", 13, createCardList<x86Disks>, 0, {}, false, 0x416ba6},
    {GAMEBOYSCREEN, "Game Boy", "From SD card", 1, createCardList<gameBoyGames>, 0, {}, false, 0x5a9c34},
    {NESSCREEN, "NES", "From SD card", 11, createCardList<nesGames>, 0, {}, false, 0xc0304c},
    {VIDEOSCREEN, "Videos", "From SD card", 12, createCardList<videoFiles>, 0, {}, false, 0x8a4cd0},
    {SETTINGSSCREEN, "Settings", "Sound, USB", 7, create<SettingsScreen>, 0, {}, false, 0xc8801c},
    {ABOUTSCREEN, "About", "Who made this", 8, create<AboutScreen>, 0, {}, false, 0x2c6cd8},
    // Built-in games. The levels of scripts are the ones in their first lines.
    {BLOCKSSCREEN, "Blocks", "", 3, createScript<BLOCKSSCREEN, blocksScript, blocksScriptEnd>, 3, {"Easy", "Normal", "Hard"}, true},
    {GARDENSNAKESCREEN, "Garden Snake", "", 0, createScript<GARDENSNAKESCREEN, gardenSnakeScript, gardenSnakeScriptEnd>, 3, {"Meadow", "Fence", "Maze"}, true},
    {SLIDE2048SCREEN, "2048", "", 2, createScript<SLIDE2048SCREEN, slide2048Script, slide2048ScriptEnd>, 0, {}, true},
    {MINESWEEPERSCREEN, "Minesweeper", "", 4, createScript<MINESWEEPERSCREEN, minesweeperScript, minesweeperScriptEnd>, 3, {"Easy", "Medium", "Hard"}, true},
    {TICTACTOESCREEN, "Tic Tac Toe", "", 5, createScript<TICTACTOESCREEN, ticTacToeScript, ticTacToeScriptEnd>, 4, {"Easy", "Normal", "Hard", "2 players"}, true},
    {NINJAFROGSCREEN, "Ninja Frog", "", 6, createScript<NINJAFROGSCREEN, ninjaFrogScript, ninjaFrogScriptEnd>, 5, {"Stage 1", "Stage 2", "Stage 3", "Stage 4", "Stage 5"}, true},
};

const uint8_t screenCount = sizeof(screenRegistry) / sizeof(screenRegistry[0]);
const uint8_t homeScreenCount = 8;

int8_t findScreen(uint8_t screenId) {
    for (uint8_t i = 0; i < screenCount; i++)
        if(screenRegistry[i].id == screenId)
            return i;
    return -1;
}
