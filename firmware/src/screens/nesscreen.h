#pragma once

#include "engine/batterysave.h"
#include "engine/common.h"
#include "screens/cardgame.h"

struct Nes;
struct SoundStream;

class NesScreen : public CardGame
{
private:
    // All of these only exist while the game runs
    Nes *nes = NULL;
    SoundStream *stream = NULL;
    uint8_t *prgRam = NULL, *chrRam = NULL;

    const uint8_t *rom; // Not owned by this class
    Display *display = NULL;
    BatterySave save;
    const char *errorText = NULL;
    uint16_t exitHoldTime = 0;
    uint8_t buttons = 0;

    void load(Display *display);
    void fail(const char *text);
    void freeMemory();
    static uint16_t *getLine(void *user, int line);
    static void playSamples(void *user, const int16_t *samples, int count);

public:
    NesScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint8_t option, const uint8_t *rom, const char *savePath);
    ~NesScreen();

    bool finishSave() override;
    void update(uint16_t deltaTimeMS) override;
    void draw(Display *display) override;
    void keyPressed(uint8_t key) override;
    void keyReleased(uint8_t key) override;
};
