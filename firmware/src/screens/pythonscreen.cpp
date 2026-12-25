#include "screens/pythonscreen.h"

#include <stdio.h>
#include <string.h>
#include <algorithm>

#include "engine/cardsave.h"
#include "engine/game.h"
#include "engine/storage.h"
#include "engine/theme.h"
#include "python/pygame.h"

#define PYTHON_STACK (8 * 1024)
#define MAX_PYTHON_HEAP (48 * 1024)
#define MIN_PYTHON_HEAP (16 * 1024)
// Stays free for saving the score
#define OTHER_MEMORY (6 * 1024)
#define MAX_SCRIPT_SIZE (256 * 1024)
// A press of Select stops a script that has been running for this time. Until then,
// the game gets to know of it as usual.
#define SLOW_CALL_MS 200

// Python cannot use the usual stack, as that has only 2 KB
#ifdef __arm__
static void __attribute__((naked, noinline)) callWithStack(void (*function)(), void *top) {
    asm volatile(
        "push {r4, lr}\n"
        "mov r4, sp\n"
        "mov sp, r1\n"
        "blx r0\n"
        "mov sp, r4\n"
        "pop {r4, pc}\n");
}
#else
static void callWithStack(void (*function)(), void *) { function(); }
#endif

// The rules and drawing come from the script, and everything else from Game
class PythonGame : public Game {
private:
    char endText[32];

public:
    uint8_t *const stackTop;
    Display *display = NULL; // Only while the game draws
    PyResult result = PY_OK;
    timetype callStart = 0;
    uint32_t bestScore;
    bool bestScoreChanged = false;

    PythonGame(const GameSetup &setup, uint8_t *stackTop) : Game(setup), stackTop(stackTop), bestScore(setup.highScore) {}

    // Runs a function on the stack for Python, unless there was an error before
    template <class F>
    void run(F function) {
        if(this->result != PY_OK)
            return;
        static F *current;
        current = &function;
        this->callStart = getTime();
        callWithStack([] { (*current)(); }, this->stackTop);
    }
    void call(PyEvent event, int argument = 0) {
        this->run([&] { this->result = pyCall(event, argument); });
    }

    void onStart() override { this->call(PY_ON_START); }
    void onTick() override { this->call(PY_ON_TICK); }
    void onUpdate(uint16_t deltaTimeMS) override { this->call(PY_ON_UPDATE, deltaTimeMS); }
    void onKey(uint8_t key) override { this->call(PY_ON_KEY, key); }
    void onKeyHeld(uint8_t key) override { this->call(PY_ON_KEY_HELD, key); }
    void onKeyReleased(uint8_t key) override { this->call(PY_ON_KEY_RELEASED, key); }
    void onDraw(Display *display) override {
        this->display = display;
        this->call(PY_ON_DRAW);
        this->display = NULL;
        // Once per frame, so that all frames take about the same time
        this->run([] { pyCollect(); });
    }

    void end(const char *text, int length, const SoundEffect &sound) {
        if(!this->isPlaying())
            return;
        snprintf(this->endText, sizeof(this->endText), "%.*s", length, text);
        this->gameOver(this->endText, sound);
    }

    using Game::highScore;
    using Game::isHeld;
    using Game::isPlaying;
    using Game::pause;
    using Game::score;
    using Game::setKeyRepeat;
    using Game::setMusic;
    using Game::setScore;
    using Game::setTickTime;
    using Game::waitForStart;
};

// Python has no pointer to it. There is only one game at a time.
static PythonGame *current = NULL;

static void onHighScore(uint32_t score) {
    current->bestScore = score;
    current->bestScoreChanged = true;
}

// The functions for the Python module

uint16_t pgColor(int color) {
    uint16_t value = Color((uint32_t)color).value;
    return value == PG_TRANSPARENT ? 0 : value;
}

bool pgCanDraw() { return current->display != NULL; }
void pgClear(int color) { current->display->clear(Color((uint32_t)color)); }

void pgFillRect(int x, int y, int width, int height, int color) {
    if(width > 0 && height > 0)
        current->display->fillRect(Rect2(x, y, width, height), Color((uint32_t)color));
}

void pgRect(int x, int y, int width, int height, int color) {
    if(width > 0 && height > 0)
        current->display->rect(Rect2(x, y, width, height), Color((uint32_t)color));
}

void pgImage(int x, int y, int width, int height, const uint16_t *pixels) {
    const Area &area = current->display->getArea();
    const int left = std::max(x, area.left), right = std::min(x + width, area.right);
    const int top = std::max(y, area.top), bottom = std::min(y + height, area.bottom);
    if(left >= right)
        return;
    for (int row = top; row < bottom; row++) {
        const uint16_t *src = pixels + (row - y) * width + (left - x);
        Color *dest = current->display->getRow(row) + left;
        for (int column = left; column < right; column++, src++, dest++)
            if(*src != PG_TRANSPARENT)
                dest->value = *src;
    }
}

static const Font *const fonts[] = {&smallFont, &normalFont, &largeFont, &pixelFont};
static_assert(sizeof(fonts) / sizeof(fonts[0]) == PG_FONT_COUNT);

void pgText(const char *text, int length, int x, int y, int scale, PgAlign align, PgFont font, int color) {
    static const Align aligns[] = {Align::LEFT, Align::CENTER, Align::RIGHT};
    const std::string_view view(text, length);
    if(font == PG_FONT_OUTLINED)
        drawText(current->display, view, x, y, aligns[align], scale);
    else
        drawText(current->display, *fonts[font], view, x, y, Color((uint32_t)color), aligns[align], scale);
}

int pgTextWidth(const char *text, int length, int scale, PgFont font) {
    const std::string_view view(text, length);
    return font == PG_FONT_OUTLINED ? alphanumfont.getTextWidth(view, scale) : getTextWidth(*fonts[font], view, scale);
}

void pgSetTickTime(int ms) { current->setTickTime(ms); }
void pgWaitForStart() { current->waitForStart(); }
void pgPause() { current->pause(); }
bool pgIsPlaying() { return current->isPlaying(); }
bool pgIsHeld(int key) { return current->isHeld(key); }
void pgSetKeyRepeat(int delayMS, int intervalMS) { current->setKeyRepeat(delayMS, intervalMS); }
void pgSetMusic(const char *melody, const char *bass) { current->setMusic(melody, bass); }
void pgSetScore(int score) { current->setScore(score); }
int pgScore() { return current->score(); }
int pgHighScore() { return current->highScore(); }
int pgRandom(int count) { return randomInt(count); }

// In the order of the names in modgametiger.c
static const SoundEffect *const sounds[] = {
    &SOUND_CLICK, &SOUND_SELECT, &SOUND_MOVE, &SOUND_DROP, &SOUND_PICKUP, &SOUND_BONUS,
    &SOUND_JUMP, &SOUND_HIT, &SOUND_EXPLOSION, &SOUND_WIN, &SOUND_LOSE,
};
static_assert(sizeof(sounds) / sizeof(sounds[0]) == PG_SOUND_COUNT);

void pgPlaySound(int sound) { playSound(*sounds[sound]); }
void pgGameOver(const char *text, int length, int sound) { current->end(text, length, *sounds[sound]); }

bool pgShouldStop() {
    return isKeyDown(KEY_SELECT) && getTimeDiffMS(current->callStart) > SLOW_CALL_MS;
}

// The screen

PythonScreen::PythonScreen(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *script, uint32_t size, const char *savePath)
    : CardGame(ScreenEnum::PYTHONSCREEN, rcb, hscb, option) {
    snprintf(this->savePath, sizeof(this->savePath), "%s", savePath);
    this->load(script, size);
}

PythonScreen::~PythonScreen() {
    this->stop();
}

void PythonScreen::load(const uint8_t *script, uint32_t size) {
    uint8_t score[4] = {};
    pyErrorLine = 0;
    pyError = this->errorText;
    if(loadCardSave(this->savePath, score, sizeof(score), NULL) == CARD_SAVE_ERROR) {
        // Playing would replace the score with a lower one
        snprintf(pyError, sizeof(this->errorText), "Cannot read the high score of this game");
        this->state = FAILED;
        return;
    }
    const size_t free = getFreeMemory(), others = PYTHON_STACK + OTHER_MEMORY;
    if(free < others + MIN_PYTHON_HEAP) {
        snprintf(pyError, sizeof(this->errorText), "Not enough memory");
        this->state = FAILED;
        return;
    }
    const size_t heapSize = std::min(free - others, (size_t)MAX_PYTHON_HEAP) & ~(size_t)15;
    this->memory = new uint8_t[PYTHON_STACK + heapSize];
    uint8_t *stackTop = (uint8_t*)((uintptr_t)(this->memory + PYTHON_STACK) & ~(uintptr_t)7);
    const uint32_t highScore = score[0] | score[1] << 8 | score[2] << 16 | (uint32_t)score[3] << 24;
    this->game = current = new PythonGame({ScreenEnum::PYTHONSCREEN, this->returnCallBack, onHighScore, highScore, this->option}, stackTop);
    this->game->run([&] {
        pyStart(this->memory + PYTHON_STACK, heapSize, PYTHON_STACK);
        current->result = pyLoad((const char*)script, size);
    });
    if(this->game->result == PY_OK)
        this->game->begin();
    this->checkResult();
}

// Ends the game if the script had an error or was stopped
void PythonScreen::checkResult() {
    if(this->game == NULL || this->game->result == PY_OK)
        return;
    this->saveScore();
    this->state = this->game->result == PY_ERROR ? FAILED : STOPPED;
    this->stop();
}

void PythonScreen::stop() {
    if(this->game == NULL)
        return;
    uint8_t *stackTop = this->game->stackTop;
    // Stops the music, which Python still has in its memory
    delete this->game;
    this->game = current = NULL;
    callWithStack([] { pyEnd(); }, stackTop);
    delete[] this->memory;
    this->memory = NULL;
}

void PythonScreen::saveScore() {
    if(this->game == NULL || !this->game->bestScoreChanged)
        return;
    const uint32_t best = this->game->bestScore;
    const uint8_t score[4] = {(uint8_t)best, (uint8_t)(best >> 8), (uint8_t)(best >> 16), (uint8_t)(best >> 24)};
    // Try again with a card that was taken out and put back
    this->saveFailed = !storeCardSave(this->savePath, score, sizeof(score), NULL)
        && !(openStorage() == STORAGE_READY && storeCardSave(this->savePath, score, sizeof(score), NULL));
    this->game->bestScoreChanged = false;
}

bool PythonScreen::finishSave() {
    // Also tries again if it failed before
    if(this->game != NULL && this->saveFailed)
        this->game->bestScoreChanged = true;
    this->saveScore();
    return !this->saveFailed;
}

void PythonScreen::update(uint16_t deltaTimeMS) {
    if(this->state == PLAYING) {
        this->game->update(deltaTimeMS);
        this->checkResult();
        this->saveScore();
    } else if(this->state == STOPPED && !isKeyDown(KEY_SELECT))
        this->returnCallBack(this->screenId, this->option);
}

void PythonScreen::draw(Display *display) {
    if(this->state == PLAYING) {
        this->game->draw(display);
        this->checkResult();
        if(this->state == PLAYING)
            return;
    }
    display->clear(THEME_BACKGROUND);
    if(this->state != FAILED)
        return;
    drawTitle(display, "Error in the script");
    drawPanel(display, Rect2(8, 32, DISPLAY_WIDTH - 16, 182), 9, false);
    int y = 38;
    if(pyErrorLine > 0) {
        drawText(display, largeFont, NumberText("Line ", pyErrorLine), 18, y, THEME_HIGHLIGHT);
        y += largeFont.height + 2;
    }
    drawWrappedText(display, normalFont, this->errorText, 18, y, THEME_TEXT, DISPLAY_WIDTH - 36, 5);
    drawKeyHints(display, {{"A", "Back"}});
}

void PythonScreen::keyPressed(uint8_t key) {
    if(this->state == PLAYING) {
        this->game->keyPressed(key);
        this->checkResult();
    } else if(this->state == FAILED && (key == KEY_A || key == KEY_B || key == KEY_SELECT))
        this->returnCallBack(this->screenId, this->option);
}

void PythonScreen::keyReleased(uint8_t key) {
    if(this->state == PLAYING) {
        this->game->keyReleased(key);
        this->checkResult();
    }
}

void PythonScreen::keyDown(uint8_t key) {
    if(this->state == PLAYING) {
        this->game->keyDown(key);
        this->checkResult();
    }
}

// For the list of games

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
static const char *const extensions[] = {".py", NULL};
static const RomFormat pythonFormat = {folders, extensions, ".py.sav", checkScript};

const CardGameKind pythonGames = {PYTHONSCREEN, "Python", true, &pythonFormat, "No games in the folder python", "This is not a Python script", createPython};
