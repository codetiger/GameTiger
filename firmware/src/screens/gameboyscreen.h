#pragma once

#include <setjmp.h>

#include "engine/common.h"
#include "engine/screen.h"

struct gb_s;

class GameBoyScreen : public Screen
{
private:
    gb_s *gb = NULL;
    const char *errorText = NULL;
    uint16_t exitHoldTime = 0;

    // Unused part of the frame buffer
    uint8_t *pictureMemory = NULL;
    size_t pictureFreeSize = 0;
    void *heapBlocks[3]; // For work, video and cartridge memory
    uint8_t heapBlockCount = 0;

    // Only for games that keep their memory without power
    bool hasBattery = false, hasClock = false;
    char *savePath = NULL; // On the SD card, or NULL for built-in games
    bool saveFailed = false;
    uint32_t gameId = 0, cartRamSize = 0;
    uint16_t quietTime = 0; // Since the last change of the memory
    uint16_t unsavedTime = 0;

    void load(Display *display);
    void loadPalette();
    uint8_t *allocate(size_t size);
    void freeMemory();
    void loadSave();
    bool loadSaveFile();
    bool storeSaveFile();
    void save();
    void updateSave(uint16_t deltaTimeMS);
    void fail(const char *text);

public:
    GameBoyScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    // Runs this game of the SD card instead of a built-in one
    GameBoyScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint8_t option, const uint8_t *rom, const char *savePath);
    ~GameBoyScreen();

    // Saves the last changes. Returns false if that was not possible. Call it before
    // deleting the screen, to tell the player.
    bool finishSave();

    // Used by the callbacks of the emulator

    const uint8_t *rom; // Not owned by this class
    uint8_t *cartRam = NULL;
    bool cartRamChanged = false; // Since the last frame
    Display *display = NULL;
    // For games of the original Game Boy. Indexed by the pixel value of the
    // emulator: layer in bits 4 and 5, shade in bits 0 and 1
    Color palette[0x34];
    // Where to continue after an error, as the emulator cannot
    jmp_buf errorExit;

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
    void keyReleased(uint8_t key);
};
