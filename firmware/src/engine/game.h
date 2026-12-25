#ifndef _GAME_TIGER_GAME_H
#define _GAME_TIGER_GAME_H

#include <stdint.h>

// Everything a game needs, so that games only have to include this file
#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "engine/grid.h"
#include "engine/random.h"
#include "engine/screen.h"
#include "engine/sound.h"
#include "engine/text.h"

// Passed on to the Game constructor. Games do not need to look inside.
struct GameSetup {
    ScreenEnum id;
    ReturnCallback returnCallBack;
    HighScoreCallback highScoreCallBack;
    uint32_t highScore;
    uint8_t option;
};

// Base class of all games. It takes care of starting, pausing, restarting and
// leaving a game, of the high score, and of the texts and keys for all of this.
// See docs/game_api.md.
class Game : public Screen {
private:
    enum class State { READY, PLAYING, PAUSED, OVER };

    // After the end, the board stays visible for this time before the text
    // appears. Keys are ignored until then, so that a late key press does not
    // restart the game.
    static constexpr uint16_t END_DELAY_MS = 800;
    // Longer frames are shortened, so that the game does not jump
    static constexpr uint16_t MAX_FRAME_MS = 100;

    State state = State::READY;
    bool firstStart = true;
    const char *endText = "";
    uint16_t endTime = 0;
    uint8_t choice = 0; // In the menu of a paused or finished game

    uint32_t currentScore = 0, savedScore;
    bool newHighScore = false;

    const char *melody = NULL, *bass = NULL;

    uint16_t tickMS = 0, tickTime = 0;

    uint16_t repeatDelay = 0, repeatInterval = KEY_REPEAT_MS;
    uint8_t heldKeys = 0; // One bit per key that the game knows is pressed
    uint16_t heldTime[KEY_COUNT];

    void start();
    void quit();
    void saveScore();
    void resume();
    void choose();
    void drawMenu(Display *display);

public:
    Game(const GameSetup &setup);
    ~Game();

    // Starts the first round. Called once, after the game has been created.
    void begin() { this->start(); }

    // Called by the system. Games override the functions below instead.
    void update(uint16_t deltaTimeMS) final;
    void draw(Display *display) final;
    void keyPressed(uint8_t key) final;
    void keyReleased(uint8_t key) final;
    void keyDown(uint8_t key) final;

protected:
    // Functions for a game to override. Apart from onStart, onDraw and
    // onKeyReleased, they are only called while the game is being played.

    // Sets everything up for a new round, also when the player tries again
    virtual void onStart() = 0;
    // Draws the whole screen
    virtual void onDraw(Display *display) = 0;
    // Called at the steady rate set with setTickTime
    virtual void onTick() {}
    // Called on every frame, for smooth movement
    virtual void onUpdate(uint16_t deltaTimeMS) {}
    // A key was pressed. Start and Select never arrive here.
    virtual void onKey(uint8_t key) {}
    // Called again and again while a key is held, see setKeyRepeat
    virtual void onKeyHeld(uint8_t key) {}
    // Also called while the game is paused, for keys that onKey got before
    virtual void onKeyReleased(uint8_t key) {}

    // Functions for a game to call

    // Shows "Press A to start" before the first round. Call it in onStart.
    void waitForStart();
    void pause();
    // Ends the round, saves the high score and plays a sound. The text must stay
    // valid, so pass a fixed one.
    void gameOver(const char *text = "Game Over", const SoundEffect &sound = SOUND_LOSE);
    void gameWon(const char *text = "You won") { this->gameOver(text, SOUND_WIN); }
    bool isPlaying() const { return this->state == State::PLAYING; }
    bool isPaused() const { return this->state == State::PAUSED; }

    // Time between onTick calls. 0 stops them.
    void setTickTime(uint16_t ms) { this->tickMS = ms; }
    // How much of the time until the next onTick has passed, from 0 to 1. Draw things
    // between their last two places with it, so that they move smoothly.
    float tickPart() const {
        return this->tickMS == 0 || this->tickTime >= this->tickMS ? 1 : (float)this->tickTime / this->tickMS;
    }
    // Time before the first onKeyHeld call and between the following ones, in
    // steps of KEY_REPEAT_MS. Without this, they come every KEY_REPEAT_MS.
    void setKeyRepeat(uint16_t delayMS, uint16_t intervalMS);
    bool isHeld(uint8_t key) const { return this->heldKeys & (1 << key); }

    // Music for the round, in RTTTL format. Call it in onStart. It loops, and stops
    // on its own when the game is paused or over.
    void setMusic(const char *melody, const char *bass = NULL) {
        this->melody = melody;
        this->bass = bass;
    }

    // The score starts at 0 in each round
    void addScore(uint32_t points) { this->currentScore += points; }
    void setScore(uint32_t score) { this->currentScore = score; }
    uint32_t score() const { return this->currentScore; }
    // Best score, including the current round
    uint32_t highScore() const { return this->currentScore > this->savedScore ? this->currentScore : this->savedScore; }
};

#endif
