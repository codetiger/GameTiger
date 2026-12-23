#pragma once

#include "engine/common.h"
#include "engine/screen.h"

class GameBoyScreen : public Screen
{
private:
    timetype lastUpdate;

    void* gb_ptr;
    const char *errorText;
    uint16_t exitHoldTime;

    void fail(const char *text);

public:
    GameBoyScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~GameBoyScreen();

	/* Pointer to the GB ROM image. Not owned by this class. */
    uint8_t *rom;
	/* Pointer to allocated memory holding save file. */
	uint8_t *cart_ram;

    Display *display;
    
    Color *palette;

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
    void keyReleased(uint8_t key);
};
