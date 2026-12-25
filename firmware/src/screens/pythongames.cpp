// Python games for the list. Not a part of pythonscreen.cpp, as the simulator has no
// card.

#include <string.h>

#include "screens/pythonscreen.h"

#define MAX_SCRIPT_SIZE (4 * 1024 * 1024) // With its pictures

static RomCopy::Status checkScript(FIL &file, uint32_t &size) {
    char start[128];
    UINT length;
    if(f_read(&file, start, sizeof(start), &length) != FR_OK)
        return RomCopy::READ_ERROR;
    if(length == 0 || memchr(start, 0, length) != NULL)
        return RomCopy::NOT_A_GAME;
    size = f_size(&file);
    return size > MAX_SCRIPT_SIZE ? RomCopy::TOO_LARGE : RomCopy::COPYING;
}

static CardGame *createPython(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, uint32_t size, const char *savePath) {
    return new PythonScreen(rcb, hscb, option, rom, size, savePath);
}

static const char *const folders[] = {"/python", NULL};
static const char *const extensions[] = {".py", ".game", NULL};
static const RomFormat pythonFormat = {folders, extensions, ".py.sav", checkScript, "# Levels:"};

const CardGameKind pythonGames = {PYTHONSCREEN, "Python", true, &pythonFormat, "No games in the folder python", "This is not a Python script", "This script does not work", createPython};
