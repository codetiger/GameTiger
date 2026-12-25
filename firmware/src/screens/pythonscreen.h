#ifndef _GAME_TIGER_PYTHONSCREEN_H
#define _GAME_TIGER_PYTHONSCREEN_H

#include <stddef.h>
#include <stdint.h>

#include "engine/romstore.h"
#include "python/pyrunner.h"
#include "screens/cardgame.h"

class PythonGame;

// Runs a game written in Python. Shows the error if it has one.
class PythonScreen : public CardGame {
private:
    // STOPPED waits until Select is released, so that the list does not see it
    enum State { PLAYING, FAILED, STOPPED };

    State state = PLAYING;
    char savePath[SAVE_PATH_SIZE]; // Empty if the game is built in
    char errorText[PY_ERROR_SIZE];
    uint8_t *memory = NULL; // For Python: its stack, followed by its state and heap
    PythonGame *game = NULL;
    bool scoreFailed = false, dataFailed = false; // The last try to save them

    void load(const uint8_t *script, uint32_t size, uint32_t highScore);
    bool isBuiltIn() const { return this->savePath[0] == 0; }
    // Other games have the checksum of their rom there
    uint32_t getFlashId() const { return 0x50590000 + this->screenId; }
    void checkResult();
    void stop();
    void save(bool isEnd);

public:
    PythonScreen(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *script, uint32_t size, const char *savePath);
    // For a built-in game, which has its high score and progress in the flash
    PythonScreen(ScreenEnum id, ReturnCallback rcb, HighScoreCallback hscb, uint32_t highScore, uint8_t option, const uint8_t *script, uint32_t size);
    ~PythonScreen();

    bool finishSave() override;

    void update(uint16_t deltaTimeMS) override;
    void draw(Display *display) override;
    void keyPressed(uint8_t key) override;
    void keyReleased(uint8_t key) override;
    void keyDown(uint8_t key) override;
};

#endif
