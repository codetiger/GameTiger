#include "engine/game.h"

#include <stdio.h>
#include <algorithm>

Game::Game(const GameSetup &setup)
    : Screen(setup.id, setup.returnCallBack, setup.highScoreCallBack, setup.option), savedScore(setup.highScore) {
}

Game::~Game() {
    stopMusic();
}

void Game::start() {
    this->state = State::PLAYING;
    this->currentScore = 0;
    this->newHighScore = false;
    this->tickTime = 0;
    this->heldKeys = 0;
    this->onStart();
    this->firstStart = false;
    if(this->melody && this->state != State::OVER) {
        playMusic(this->melody, this->bass);
        pauseMusic(this->state != State::PLAYING);
    }
}

void Game::waitForStart() {
    if(this->firstStart)
        this->state = State::READY;
}

void Game::pause() {
    if(this->state != State::PLAYING)
        return;
    this->state = State::PAUSED;
    pauseMusic(true);
    playSound(SOUND_CLICK);
    this->saveScore();
}

void Game::gameOver(const char *text, const SoundEffect &sound) {
    if(this->state != State::PLAYING)
        return;
    this->state = State::OVER;
    this->endText = text;
    this->endTime = 0;
    stopMusic();
    playSound(sound);
    this->saveScore();
}

void Game::saveScore() {
    if(this->currentScore <= this->savedScore)
        return;
    this->savedScore = this->currentScore;
    this->newHighScore = true;
    this->highScoreCallBack(this->savedScore);
}

void Game::setKeyRepeat(uint16_t delayMS, uint16_t intervalMS) {
    this->repeatDelay = delayMS;
    this->repeatInterval = std::max(intervalMS, (uint16_t)KEY_REPEAT_MS);
}

void Game::update(uint16_t deltaTimeMS) {
    deltaTimeMS = std::min(deltaTimeMS, MAX_FRAME_MS);
    if(this->state == State::OVER && this->endTime < END_DELAY_MS)
        this->endTime += deltaTimeMS;
    if(this->state != State::PLAYING)
        return;

    this->onUpdate(deltaTimeMS);

    this->tickTime += deltaTimeMS;
    if(this->tickMS == 0)
        this->tickTime = 0;
    // A tick can end the game or change the tick time
    while(this->state == State::PLAYING && this->tickMS > 0 && this->tickTime >= this->tickMS) {
        this->tickTime -= this->tickMS;
        this->onTick();
    }
}

void Game::quit() {
    this->saveScore();
    playSound(SOUND_CLICK);
    this->returnCallBack(this->screenId, this->option);
}

void Game::keyPressed(uint8_t key) {
    if(key == KEY_SELECT) {
        this->quit();
        return;
    }

    if(this->state == State::PLAYING) {
        if(key == KEY_START) {
            this->pause();
            return;
        }
        this->heldKeys |= 1 << key;
        this->heldTime[key] = 0;
        this->onKey(key);
        return;
    }

    if(this->state == State::OVER && this->endTime < END_DELAY_MS)
        return;
    if(key == KEY_B)
        this->quit();
    else if(key == KEY_A || key == KEY_START) {
        playSound(SOUND_SELECT);
        if(this->state == State::OVER)
            this->start();
        else {
            this->state = State::PLAYING;
            pauseMusic(false);
        }
    }
}

void Game::keyReleased(uint8_t key) {
    if(!this->isHeld(key))
        return;
    this->heldKeys &= ~(1 << key);
    this->onKeyReleased(key);
}

void Game::keyDown(uint8_t key) {
    // Leaves out keys that were pressed for the pause or end text
    if(this->state != State::PLAYING || !this->isHeld(key))
        return;

    this->heldTime[key] += KEY_REPEAT_MS;
    if(this->heldTime[key] < this->repeatDelay)
        return;
    if(this->heldTime[key] >= this->repeatDelay + this->repeatInterval)
        this->heldTime[key] -= this->repeatInterval;
    else if(this->heldTime[key] >= this->repeatDelay + KEY_REPEAT_MS)
        return;
    this->onKeyHeld(key);
}

void Game::draw(Display *display) {
    this->onDraw(display);

    if(this->state == State::READY)
        this->drawPanel(display, NULL, false, "Press A to start", NULL);
    else if(this->state == State::PAUSED)
        this->drawPanel(display, "Game Paused", true, "Press A to continue", "Press B to quit");
    else if(this->state == State::OVER && this->endTime >= END_DELAY_MS)
        this->drawPanel(display, this->endText, true, "Press A to play again", "Press B to quit");
}

void Game::drawPanel(Display *display, const char *title, bool showScore, const char *actionA, const char *actionB) {
    // Games without a score do not show one
    showScore = showScore && this->highScore() > 0;

    const int MARGIN = 12;
    int height = 2 * MARGIN + 12 + (title ? 28 : 0) + (showScore ? 24 : 0) + (actionB ? 20 : 0);
    int y = (DISPLAY_HEIGHT - height) / 2;
    display->fillRect(Rect2(30, y, DISPLAY_WIDTH - 60, height), BLACKCOLOR, 170);
    y += MARGIN;

    if(title) {
        drawTextCentered(display, title, y, 2);
        y += 28;
    }
    if(showScore) {
        char text[48];
        if(this->newHighScore)
            snprintf(text, sizeof(text), "Score %lu - New high score", (unsigned long)this->currentScore);
        else
            snprintf(text, sizeof(text), "Score %lu - Best %lu", (unsigned long)this->currentScore, (unsigned long)this->savedScore);
        drawTextCentered(display, text, y);
        y += 24;
    }
    drawTextCentered(display, actionA, y);
    if(actionB)
        drawTextCentered(display, actionB, y + 20);
}
