#include "screens/pythonscreen.h"

#include <math.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <memory>

#include "engine/cardsave.h"
#include "engine/effects.h"
#include "engine/game.h"
#include "engine/gamesave.h"
#include "engine/random.h"
#include "engine/storage.h"
#include "engine/theme.h"
#include "python/pygame.h"

#ifndef SIMULATOR
#define PYTHON_STACK (8 * 1024)
#define MAX_PYTHON_HEAP (48 * 1024)
#else // The pointers of a computer are larger
#define PYTHON_STACK (16 * 1024)
#define MAX_PYTHON_HEAP (96 * 1024)
#endif
#define MIN_PYTHON_HEAP (16 * 1024)
// Stays free for saving the score
#define OTHER_MEMORY (6 * 1024)
// A press of Select stops a script that has been running for this time. Until then,
// the game gets to know of it as usual.
#define SLOW_CALL_MS 200
// Progress is not written more often than this, and at the end
#define DATA_INTERVAL_MS 1000
// The flash only lasts for about 100000 of them
#define FLASH_DATA_INTERVAL_MS 20000
// The progress of a built-in game in the flash, padded with zeros
#define FLASH_DATA_SIZE 4096
static_assert(FLASH_DATA_SIZE >= PG_DATA_SIZE);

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
    const char *data = NULL; // The progress to save, in the memory of Python
    int dataLength = 0;
    bool dataChanged = false;
    uint16_t dataTime = FLASH_DATA_INTERVAL_MS; // Since it was written
    Effects effects;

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

    void onStart() override {
        this->effects.clear();
        this->call(PY_ON_START);
    }
    void onTick() override { this->call(PY_ON_TICK); }
    void onUpdate(uint16_t deltaTimeMS) override { this->call(PY_ON_UPDATE, deltaTimeMS); }
    void onKey(uint8_t key) override { this->call(PY_ON_KEY, key); }
    void onKeyHeld(uint8_t key) override { this->call(PY_ON_KEY_HELD, key); }
    void onKeyReleased(uint8_t key) override { this->call(PY_ON_KEY_RELEASED, key); }
    void onDraw(Display *display) override {
        this->display = display;
        this->call(PY_ON_DRAW);
        this->effects.draw(display);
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

    int getLevel() const { return this->option; }

    using Game::highScore;
    using Game::isHeld;
    using Game::isPaused;
    using Game::isPlaying;
    using Game::pause;
    using Game::score;
    using Game::setKeyRepeat;
    using Game::setMusic;
    using Game::setScore;
    using Game::setTickTime;
    using Game::tickPart;
    using Game::waitForStart;
};

// Python has no pointer to it. There is only one game at a time.
static PythonGame *current = NULL;
static const PicturesHeader *pictures = NULL; // Of the current game
static const char *savedData = NULL; // Only while a script starts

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

// While the screen shakes, everything is a bit away from its place
static int shakenX(int x) { return x + current->effects.offsetX; }
static int shakenY(int y) { return y + current->effects.offsetY; }

void pgFillRect(int x, int y, int width, int height, int color, int alpha) {
    if(width > 0 && height > 0)
        current->display->fillRect(Rect2(shakenX(x), shakenY(y), width, height), Color((uint32_t)color), alpha);
}

void pgRect(int x, int y, int width, int height, int color) {
    if(width > 0 && height > 0)
        current->display->rect(Rect2(shakenX(x), shakenY(y), width, height), Color((uint32_t)color));
}

void pgRoundRect(int x, int y, int width, int height, int radius, int color) {
    if(width > 0 && height > 0)
        fillRoundRect(current->display, Rect2(shakenX(x), shakenY(y), width, height), std::min(radius, std::min(width, height) / 2), Color((uint32_t)color));
}

void pgLine(int x1, int y1, int x2, int y2, int width, int color) {
    const int moveX = shakenX(0) * 16, moveY = shakenY(0) * 16;
    drawLine(current->display, x1 + moveX, y1 + moveY, x2 + moveX, y2 + moveY, width, Color((uint32_t)color));
}

void pgRing(int x, int y, int radius, int width, int part, int color) {
    if(part <= 0)
        return;
    const float angle = part * (2 * (float)M_PI / 1024);
    drawRing(current->display, x + shakenX(0) * 16, y + shakenY(0) * 16, radius, width, Color((uint32_t)color),
        part >= 1024, sinf(angle) * 1024, -cosf(angle) * 1024);
}

void pgImage(int x, int y, int width, int height, const uint16_t *pixels) {
    x = shakenX(x);
    y = shakenY(y);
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

const PicturesHeader *pgPictures() { return pictures; }

void pgSheet(const PictureSheet *sheet, int frame, int x, int y, bool flip) {
    const int width = sheet->usedWidth, height = sheet->usedHeight;
    x = shakenX(x) + (flip ? sheet->width - sheet->left - width : sheet->left);
    y = shakenY(y) + sheet->top;
    const Area &area = current->display->getArea();
    const int left = std::max(x, area.left), right = std::min(x + width, area.right);
    const int top = std::max(y, area.top), bottom = std::min(y + height, area.bottom);
    if(left >= right)
        return;
    const uint16_t *colors = (const uint16_t*)((const uint8_t*)pictures + sheet->colors);
    const uint8_t *pixels = (const uint8_t*)pictures + sheet->pixels + frame * width * height;
    const int step = flip ? -1 : 1;
    for (int row = top; row < bottom; row++) {
        const uint8_t *src = pixels + (row - y) * width + (flip ? x + width - 1 - left : left - x);
        Color *dest = current->display->getRow(row) + left, *end = dest + (right - left);
        for (; dest < end; dest++, src += step)
            if(*src != 0)
                dest->value = colors[*src];
    }
}

// Finds the pictures behind the script and a zero, and checks that nothing in there
// leads outside of them. Returns false if they are damaged.
static bool findPictures(const uint8_t *file, uint32_t &size) {
    pictures = NULL;
    const uint8_t *end = (const uint8_t*)memchr(file, 0, size);
    if(end == NULL)
        return true;
    const uint32_t start = (end - file + 4) & ~3, total = size;
    size = end - file;
    if(start + sizeof(PicturesHeader) > total)
        return false;
    const PicturesHeader *header = (const PicturesHeader*)(file + start);
    const uint32_t length = header->size;
    if(header->magic != PICTURES_MAGIC || length > total - start || header->count > 255
        || length < sizeof(PicturesHeader) + header->count * sizeof(PictureSheet))
        return false;
    const PictureSheet *sheets = (const PictureSheet*)(header + 1);
    for (uint32_t i = 0; i < header->count; i++) {
        const PictureSheet &sheet = sheets[i];
        const uint64_t pixels = (uint64_t)sheet.frames * sheet.usedWidth * sheet.usedHeight;
        if(sheet.width == 0 || sheet.height == 0 || sheet.width > 320 || sheet.height > 240 || sheet.frames == 0 || sheet.colorCount > 256
            || sheet.left + sheet.usedWidth > sheet.width || sheet.top + sheet.usedHeight > sheet.height
            || sheet.colors % 2 != 0 || (uint64_t)sheet.colors + 256 * sizeof(uint16_t) > length || sheet.pixels + pixels > length)
            return false;
    }
    pictures = header;
    return true;
}

static const Font *const fonts[] = {&smallFont, &normalFont, &largeFont, &pixelFont};
static_assert(sizeof(fonts) / sizeof(fonts[0]) == PG_FONT_COUNT);

void pgText(const char *text, int length, int x, int y, int scale, PgAlign align, PgFont font, int color) {
    static const Align aligns[] = {Align::LEFT, Align::CENTER, Align::RIGHT};
    const std::string_view view(text, length);
    x = shakenX(x);
    y = shakenY(y);
    if(font == PG_FONT_OUTLINED)
        drawText(current->display, view, x, y, aligns[align], scale);
    else
        drawText(current->display, *fonts[font], view, x, y, Color((uint32_t)color), aligns[align], scale);
}

int pgTextWidth(const char *text, int length, int scale, PgFont font) {
    const std::string_view view(text, length);
    return font == PG_FONT_OUTLINED ? alphanumfont.getTextWidth(view, scale) : getTextWidth(*fonts[font], view, scale);
}

void pgBurst(int x, int y, int color, int count, int speed, int gravity) {
    current->effects.burst(x, y, Color((uint32_t)color), count, speed, gravity);
}
void pgShake(int strength, int ms) { current->effects.shake(strength, ms); }
float pgTickPart() { return current->tickPart(); }
int pgLevel() { return current->getLevel(); }

const char *pgSavedData() { return savedData; }
void pgSaveData(const char *text, int length) {
    current->dataChanged = current->dataChanged || current->data == NULL || strcmp(current->data, text) != 0;
    current->data = text;
    current->dataLength = length;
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
    this->load(script, size, 0);
}

PythonScreen::PythonScreen(ScreenEnum id, ReturnCallback rcb, HighScoreCallback hscb, uint32_t highScore, uint8_t option, const uint8_t *script, uint32_t size)
    : CardGame(id, rcb, hscb, option), savePath("") {
    this->load(script, size, highScore);
}

PythonScreen::~PythonScreen() {
    if(this->isBuiltIn()) // Nobody asks it to do so
        this->save(true);
    this->stop();
}

// The file with the progress is next to the one with the score. It has a zero at the
// end, as it can be longer than its text.
struct DataPath {
    char text[SAVE_PATH_SIZE];
    DataPath(const char *savePath) {
        strcpy(this->text, savePath);
        strcpy(this->text + strlen(savePath) - 3, "dat");
    }
};

void PythonScreen::load(const uint8_t *script, uint32_t size, uint32_t highScore) {
    uint8_t score[4] = {};
    pyErrorLine = 0;
    pyError = this->errorText;
    std::unique_ptr<char[]> data(new char[FLASH_DATA_SIZE]());
    CardSaveResult dataResult = CARD_SAVE_NONE, scoreResult = CARD_SAVE_NONE;
    if(this->isBuiltIn()) {
        uint8_t clock[GAME_CLOCK_SIZE];
        if(loadGameSave(this->getFlashId(), (uint8_t*)data.get(), FLASH_DATA_SIZE, clock) && data[0] != 0)
            dataResult = CARD_SAVE_LOADED;
        data[PG_DATA_SIZE - 1] = 0;
    } else {
        dataResult = loadCardSave(DataPath(this->savePath).text, (uint8_t*)data.get(), PG_DATA_SIZE - 1, NULL);
        scoreResult = loadCardSave(this->savePath, score, sizeof(score), NULL);
        highScore = score[0] | score[1] << 8 | score[2] << 16 | (uint32_t)score[3] << 24;
    }
    if(!findPictures(script, size)) {
        snprintf(pyError, sizeof(this->errorText), "The pictures of this game are damaged");
        this->state = FAILED;
        return;
    }
    if(dataResult == CARD_SAVE_ERROR || scoreResult == CARD_SAVE_ERROR) {
        // Playing would replace the score with a lower one
        snprintf(pyError, sizeof(this->errorText), "Cannot read the saved data of this game");
        this->state = FAILED;
        return;
    }
    savedData = dataResult == CARD_SAVE_LOADED ? data.get() : NULL;
    const size_t free = getFreeMemory(), others = PYTHON_STACK + OTHER_MEMORY + sizeof(PythonGame);
    if(free < others + MIN_PYTHON_HEAP) {
        snprintf(pyError, sizeof(this->errorText), "Not enough memory");
        this->state = FAILED;
        return;
    }
    const size_t heapSize = std::min(free - others, (size_t)MAX_PYTHON_HEAP) & ~(size_t)15;
    this->memory = new uint8_t[PYTHON_STACK + heapSize];
    uint8_t *stackTop = (uint8_t*)((uintptr_t)(this->memory + PYTHON_STACK) & ~(uintptr_t)7);
    this->game = current = new PythonGame({(ScreenEnum)this->screenId, this->returnCallBack, onHighScore, highScore, this->option}, stackTop);
    this->game->run([&] {
        pyStart(this->memory + PYTHON_STACK, heapSize, PYTHON_STACK);
        current->result = pyLoad((const char*)script, size);
    });
    savedData = NULL;
    data.reset();
    if(this->game->result == PY_OK)
        this->game->begin();
    this->checkResult();
}

// Ends the game if the script had an error or was stopped
void PythonScreen::checkResult() {
    if(this->game == NULL)
        return;
    if(this->isBuiltIn()) // The screen can be deleted before the next update
        this->save(false);
    if(this->game->result == PY_OK)
        return;
    this->save(true);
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

static bool store(const char *path, const void *data, uint32_t size) {
    // Try again with a card that was taken out and put back
    return storeCardSave(path, (const uint8_t*)data, size, NULL)
        || (openStorage() == STORAGE_READY && finishCardSave() && storeCardSave(path, (const uint8_t*)data, size, NULL));
}

void PythonScreen::save(bool isEnd) {
    if(this->game == NULL)
        return;
    if(this->isBuiltIn()) {
        if(this->game->bestScoreChanged)
            this->highScoreCallBack(this->game->bestScore);
        this->game->bestScoreChanged = false;
    }
    if(this->game->bestScoreChanged) {
        const uint32_t best = this->game->bestScore;
        const uint8_t score[4] = {(uint8_t)best, (uint8_t)(best >> 8), (uint8_t)(best >> 16), (uint8_t)(best >> 24)};
        this->scoreFailed = !store(this->savePath, score, sizeof(score));
        this->game->bestScoreChanged = false;
    }
    const uint16_t interval = this->isBuiltIn() ? FLASH_DATA_INTERVAL_MS : DATA_INTERVAL_MS;
    if(this->game->dataChanged && (isEnd || !this->game->isPlaying() || this->game->dataTime >= interval)) {
        if(this->isBuiltIn()) {
            const uint8_t clock[GAME_CLOCK_SIZE] = {};
            std::unique_ptr<uint8_t[]> buffer(new uint8_t[FLASH_DATA_SIZE]());
            memcpy(buffer.get(), this->game->data, this->game->dataLength);
            this->dataFailed = !storeGameSave(this->getFlashId(), buffer.get(), FLASH_DATA_SIZE, clock);
        } else
            this->dataFailed = !store(DataPath(this->savePath).text, this->game->data, this->game->dataLength + 1);
        this->game->dataChanged = false;
        this->game->dataTime = 0;
    }
}

bool PythonScreen::finishSave() {
    // Also tries again if it failed before
    if(this->game != NULL) {
        this->game->bestScoreChanged |= this->scoreFailed;
        this->game->dataChanged |= this->dataFailed;
    }
    this->save(true);
    return !this->scoreFailed && !this->dataFailed;
}

void PythonScreen::update(uint16_t deltaTimeMS) {
    if(this->state == PLAYING) {
        this->game->update(deltaTimeMS);
        this->checkResult();
        if(this->game == NULL)
            return;
        if(!this->game->isPaused())
            this->game->effects.update(std::min(deltaTimeMS, (uint16_t)100));
        this->game->dataTime = std::min(this->game->dataTime + deltaTimeMS, FLASH_DATA_INTERVAL_MS);
        this->save(false);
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
