#include "engine/game.h"

#include <stdio.h>
#include <algorithm>

#include "engine/theme.h"

// What the player can do in a paused or finished game. The last one always leaves it.
static const char *const PAUSE_CHOICES[] = {"Continue", "Start again", "Back to games"};
static const char *const END_CHOICES[] = {"Play again", "Back to games"};
#define PAUSE_CHOICE_COUNT 3
#define END_CHOICE_COUNT 2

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
    this->choice = 0;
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
    this->choice = 0;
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

void Game::resume() {
    playSound(SOUND_SELECT);
    this->state = State::PLAYING;
    pauseMusic(false);
}

void Game::choose() {
    const bool isPaused = this->state == State::PAUSED;
    if(this->choice == (isPaused ? PAUSE_CHOICE_COUNT : END_CHOICE_COUNT) - 1)
        this->quit();
    else if(isPaused && this->choice == 0)
        this->resume();
    else {
        playSound(SOUND_SELECT);
        this->start();
    }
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
    if(this->state == State::READY) {
        if(key == KEY_B)
            this->quit();
        else if(key == KEY_A || key == KEY_START)
            this->resume();
        return;
    }
    const int count = this->state == State::PAUSED ? PAUSE_CHOICE_COUNT : END_CHOICE_COUNT;
    if(key == KEY_UP || key == KEY_DOWN) {
        const int next = std::max(std::min(this->choice + (key == KEY_UP ? -1 : 1), count - 1), 0);
        if(next != this->choice)
            playSound(SOUND_CLICK);
        this->choice = next;
    } else if(key == KEY_A)
        this->choose();
    else if(key == KEY_START) {
        this->choice = 0;
        this->choose();
    } else if(key == KEY_B) {
        // Some games pause with B, so pressing it once more does not leave the game
        if(this->state == State::PAUSED)
            this->resume();
        else
            this->quit();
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

    if(this->state == State::READY) {
        drawPanel(display, Rect2(70, 102, DISPLAY_WIDTH - 140, 36), 9, true);
        drawText(display, normalFont, "Press A to start", DISPLAY_WIDTH / 2, 108, THEME_TEXT, Align::CENTER);
    } else if(this->state == State::PAUSED || (this->state == State::OVER && this->endTime >= END_DELAY_MS))
        this->drawMenu(display);
}

void Game::drawMenu(Display *display) {
    const int WIDTH = 236, ROW_HEIGHT = 25, SCORE_HEIGHT = 34;
    const int left = (DISPLAY_WIDTH - WIDTH) / 2, middle = DISPLAY_WIDTH / 2;
    const bool isPaused = this->state == State::PAUSED;
    const char *const *choices = isPaused ? PAUSE_CHOICES : END_CHOICES;
    const int count = isPaused ? PAUSE_CHOICE_COUNT : END_CHOICE_COUNT;
    // Games without a score do not show one. After the end, it is large.
    const bool hasScore = this->highScore() > 0, isLarge = hasScore && !isPaused;

    const int height = 8 + largeFont.height + 4 + (hasScore ? smallFont.height + 4 : 0) + (isLarge ? SCORE_HEIGHT : 0) + count * ROW_HEIGHT + 10;
    int y = (DISPLAY_HEIGHT - height) / 2;
    drawPanel(display, Rect2(left, y, WIDTH, height), 10, true);
    fillRoundRect(display, Rect2(left + 2, y + 2, WIDTH - 4, height - 4), 8, THEME_PANEL);
    y += 8;

    // Games can end with a text of their own, which can be long
    const char *title = isPaused ? "Paused" : this->endText;
    const int textWidth = WIDTH - 20;
    if(getTextWidth(largeFont, title) <= textWidth)
        drawText(display, largeFont, title, middle, y, THEME_HIGHLIGHT, Align::CENTER);
    else {
        const int width = std::min(getTextWidth(normalFont, title), textWidth);
        drawFittedText(display, normalFont, title, middle - width / 2, y + 7, THEME_HIGHLIGHT, width);
    }
    y += largeFont.height + 4;

    char text[48];
    if(isLarge) {
        snprintf(text, sizeof(text), "%lu", (unsigned long)this->currentScore);
        // Hard edges look good at this size. A very long number is smaller.
        const int scale = getTextWidth(pixelFont, text, 3) <= textWidth ? 3 : 2;
        drawText(display, pixelFont, text, middle, y + 15 - 4 * scale, THEME_TEXT, Align::CENTER, scale);
        y += SCORE_HEIGHT;
        if(this->newHighScore)
            snprintf(text, sizeof(text), "New best score!");
        else
            snprintf(text, sizeof(text), "Best %lu", (unsigned long)this->savedScore);
    } else
        snprintf(text, sizeof(text), "Score %lu   Best %lu", (unsigned long)this->currentScore, (unsigned long)this->savedScore);
    if(hasScore) {
        drawText(display, smallFont, text, middle, y, isLarge && this->newHighScore ? THEME_HIGHLIGHT : THEME_DIM, Align::CENTER);
        y += smallFont.height + 4;
    }

    for (int i = 0; i < count; i++, y += ROW_HEIGHT) {
        const bool isSelected = i == this->choice;
        if(isSelected)
            drawPanel(display, Rect2(middle - 80, y, 160, ROW_HEIGHT), 7, true);
        drawText(display, normalFont, choices[i], middle, y, isSelected ? THEME_TEXT : THEME_DIM, Align::CENTER);
    }
}
