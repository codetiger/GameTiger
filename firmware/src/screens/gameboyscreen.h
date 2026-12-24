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

    void loadPalette();
    void freeMemory();
    void fail(const char *text);

public:
    GameBoyScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~GameBoyScreen();

    // Used by the callbacks of the emulator

    const uint8_t *rom; // Not owned by this class
    uint8_t *cartRam = NULL;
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
