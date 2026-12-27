#include "screens/romlistscreen.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <algorithm>
#include <memory>

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/cardsave.h"
#include "engine/common.h"
#include "engine/crc32.h"
#include "engine/savedata.h"
#include "engine/sound.h"
#include "engine/storage.h"
#include "engine/theme.h"
#include "generated/menuSprite.h"
#include "screens/registry.h"

#define ROWS 7
#define ROW_HEIGHT 26
#define LIST_TOP 32
#define MARGIN 16
#define DETAILS_LEFT 176 // Of the panel next to a list with built-in games
#define BUILT_IN 255 // The folder of a built-in game. Its file number is the one in the registry.
#define REPLACED 254 // The same, but not shown
#define MAX_GAMES 500
// A held key starts to repeat after the first number of keyDown calls
#define REPEAT_DELAY 16
#define REPEAT_INTERVAL 3
#define FIND_LEVELS_MS 150

static bool gameLeft;
static void onGameLeft(int8_t, uint8_t) { gameLeft = true; }

RomListScreen::RomListScreen(const CardGameKind &kind, ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(kind.id, rcb, hscb, option >= FIRST_LAST_GAME ? 1 : option), kind(kind) {
    this->openList();
    if(this->state == LIST && this->selectLast() && option >= FIRST_LAST_GAME)
        this->start();
}

RomListScreen::~RomListScreen() {
    delete this->game;
    delete this->copy;
    this->closeList();
}

bool RomListScreen::isBuiltIn(const RomEntry &entry) {
    return entry.folder == BUILT_IN;
}

uint32_t RomListScreen::getTitleId(const RomEntry &entry) {
    uint32_t id = crc32((const uint8_t*)entry.title, strlen(entry.title));
    return crc32((const uint8_t*)entry.details, strlen(entry.details), id) + isBuiltIn(entry);
}

void RomListScreen::openList() {
    this->closeList();
    this->state = LIST;

    const char *problems[] = {"No SD card found", "Format the SD card as FAT32", "Cannot read the SD card", NULL};
    const char *problem = problems[openStorage()];
    if(problem == NULL && !finishCardSave())
        problem = "Cannot write to the SD card";
    const int builtIn = this->kind.hasBuiltIn ? screenCount - homeScreenCount : 0;
    const int maxCount = this->isSingle() ? 1 : std::min(MAX_GAMES, (int)(getFreeMemory() / 2 / sizeof(RomEntry))) - builtIn;
    int found = problem == NULL ? std::min(listRoms(*this->kind.format, NULL, 0), maxCount) : 0;
    if(builtIn + found == 0) {
        this->showMessage(problem != NULL ? problem : this->kind.noGames, true);
        return;
    }
    this->cardNote = problem;
    this->entries = new RomEntry[builtIn + found];
    for (int i = 0; i < builtIn; i++) {
        RomEntry &entry = this->entries[i];
        snprintf(entry.title, sizeof(entry.title), "%s", screenRegistry[homeScreenCount + i].name);
        entry.details[0] = 0;
        entry.folder = BUILT_IN;
        entry.fileNumber = homeScreenCount + i;
    }
    if(found > 0)
        found = std::min(found, listRoms(*this->kind.format, this->entries + builtIn, found));
    this->count = builtIn + found;
    // A script on the card replaces the built-in game with its name
    for (int i = 0; i < builtIn; i++) {
        bool isReplaced = false;
        for (int j = builtIn; j < builtIn + found && screenRegistry[homeScreenCount + i].isScript; j++)
            isReplaced = isReplaced || (this->entries[j].details[0] == 0 && strcasecmp(this->entries[j].title, screenRegistry[homeScreenCount + i].name) == 0);
        if(isReplaced)
            this->entries[i].folder = REPLACED;
    }
    this->count = std::remove_if(this->entries, this->entries + this->count, [](const RomEntry &entry) { return entry.folder == REPLACED; }) - this->entries;
    // Not std::sort, as that can need more than the 4 KB of the stack
    auto isBefore = [](const RomEntry &a, const RomEntry &b) {
        int order = strcasecmp(a.title, b.title);
        return order != 0 ? order < 0 : strcasecmp(a.details, b.details) < 0;
    };
    std::make_heap(this->entries, this->entries + this->count, isBefore);
    std::sort_heap(this->entries, this->entries + this->count, isBefore);
    this->select(this->selected);
    if(this->isSingle())
        this->start();
}

void RomListScreen::closeList() {
    delete[] this->entries;
    this->entries = NULL;
    this->count = 0;
}

void RomListScreen::showMessage(const char *text, bool cardProblem) {
    this->state = MESSAGE;
    this->message = text;
    this->cardProblem = cardProblem || this->isSingle(); // Without a list, there is only this file to try again
}

void RomListScreen::select(int index) {
    this->selected = std::max(std::min(index, this->count - 1), 0);
    this->level = 1;
    this->levelCount = 0;
    this->hasLevels = false;
    this->selectedTime = 0;
    if(isBuiltIn(this->entries[this->selected]))
        this->findLevels();
}

void RomListScreen::findLevels() {
    if(this->hasLevels)
        return;
    this->hasLevels = true;
    const RomEntry &entry = this->entries[this->selected];
    const Settings &settings = getSettings();
    // Offer the level that was played last
    int last = 1;
    if(isBuiltIn(entry)) {
        this->levelCount = screenRegistry[entry.fileNumber].optionCount;
        if(screenRegistry[entry.fileNumber].id == settings.lastGame)
            last = settings.lastOption;
    } else {
        this->levelCount = readLevels(*this->kind.format, entry, this->levelNames, sizeof(this->levelNames), MAX_SCREEN_OPTIONS);
        if(settings.lastGame == this->kind.id && settings.lastTitle == getTitleId(entry))
            last = START_LAST_GAME + 1 - settings.lastOption;
    }
    if(last >= 1 && last <= this->levelCount)
        this->level = last;
}

const char *RomListScreen::getLevelName() {
    const RomEntry &entry = this->entries[this->selected];
    if(isBuiltIn(entry))
        return screenRegistry[entry.fileNumber].options[this->level - 1];
    const char *name = this->levelNames;
    for (int i = 1; i < this->level; i++)
        name += strlen(name) + 1;
    return name;
}

// Selects the game that was played last. Returns false if it is not in the list.
bool RomListScreen::selectLast() {
    const Settings &settings = getSettings();
    for (int i = 0; settings.lastGame != 0 && i < this->count; i++)
        if(getTitleId(this->entries[i]) == settings.lastTitle) {
            this->select(i);
            return true;
        }
    return false;
}

void RomListScreen::move(int distance) {
    const int before = this->selected;
    const int next = std::max(std::min(before + distance, this->count - 1), 0);
    if(next == before)
        return;
    playSound(SOUND_CLICK);
    this->select(next);
}

void RomListScreen::changeLevel(int change) {
    const int next = std::max(std::min(this->level + change, (int)this->levelCount), 1);
    if(next != this->level)
        playSound(SOUND_CLICK);
    this->level = next;
}

void RomListScreen::start() {
    this->findLevels();
    const RomEntry &entry = this->entries[this->selected];
    Settings settings = getSettings();
    settings.lastTitle = getTitleId(entry);
    if(isBuiltIn(entry)) {
        const ScreenInfo &info = screenRegistry[entry.fileNumber];
        settings.lastGame = info.id;
        settings.lastOption = this->level;
        saveSettings(settings);
        this->returnCallBack(info.id, this->level);
        return;
    }
    settings.lastGame = this->kind.id;
    settings.lastOption = START_LAST_GAME + 1 - this->level;
    saveSettings(settings);
    this->startCopy();
}

void RomListScreen::startCopy() {
    const RomEntry &entry = this->entries[this->selected];
    if(this->kind.createFromFile != NULL) {
        this->playFile(entry);
        return;
    }
    snprintf(this->title, sizeof(this->title), "%s", this->isSingle() ? this->kind.name : entry.title);
    if(this->kind.program != NULL) {
        this->copyProgram(entry);
        return;
    }
    this->state = COPYING;
    this->copy = new RomCopy(*this->kind.format);
    this->handleCopy(this->copy->open(entry));
}

// Copies the program that opens the file, unless the flash still has it
void RomListScreen::copyProgram(const RomEntry &entry) {
    std::unique_ptr<FIL> file(new FIL);
    const RomCopy::Status status = RomCopy::openFile(*this->kind.format, entry, *file, &this->fileId);
    if(status != RomCopy::READY) {
        this->showProblem(status);
        return;
    }
    f_close(file.get());
    std::unique_ptr<RomEntry> program(new RomEntry);
    if(listRoms(*this->kind.program, program.get(), 1) == 0) {
        this->showMessage(this->kind.noProgram, false);
        return;
    }
    this->state = COPYING;
    this->copy = new RomCopy(*this->kind.program);
    this->handleCopy(this->copy->open(*program));
}

void RomListScreen::handleCopy(RomCopy::Status status) {
    if(status == RomCopy::COPYING)
        return;
    if(status == RomCopy::READY)
        this->play(this->copy->getSavePath());
    delete this->copy;
    this->copy = NULL;
    if(this->kind.program != NULL && (status == RomCopy::NOT_A_GAME || status == RomCopy::NOT_SUPPORTED))
        this->showMessage(this->kind.noProgram, false); // The file is fine, but not the program
    else if(status != RomCopy::READY)
        this->showProblem(status);
}

void RomListScreen::showProblem(RomCopy::Status status) {
    switch(status) {
        case RomCopy::NOT_A_GAME: this->showMessage(this->kind.notAGame, false); break;
        case RomCopy::NOT_SUPPORTED: this->showMessage(this->kind.notSupported, false); break;
        case RomCopy::INCOMPLETE: this->showMessage("The file is incomplete", false); break;
        case RomCopy::TOO_LARGE: this->showMessage("This game is too large", false); break;
        case RomCopy::FLASH_ERROR: this->showMessage("Cannot store the game", false); break;
        default: this->showMessage("Cannot read the SD card", true); break;
    }
}

void RomListScreen::play(const char *savePath) {
    this->closeList();
    gameLeft = false;
    if(this->kind.program != NULL)
        this->game = this->kind.createProgram(onGameLeft, this->highScoreCallBack, this->level, RomCopy::getRom(), RomCopy::getRomSize(), this->fileId);
    else
        this->game = this->kind.create(onGameLeft, this->highScoreCallBack, this->level, RomCopy::getRom(), RomCopy::getRomSize(), savePath);
    this->state = PLAYING;
}

void RomListScreen::playFile(const RomEntry &entry) {
    FIL *file = new FIL;
    const RomCopy::Status status = RomCopy::openFile(*this->kind.format, entry, *file);
    if(status != RomCopy::READY) {
        delete file;
        this->showProblem(status);
        return;
    }
    this->closeList();
    gameLeft = false;
    this->game = this->kind.createFromFile(onGameLeft, this->highScoreCallBack, this->level, file);
    this->state = PLAYING;
}

void RomListScreen::update(uint16_t deltaTimeMS) {
    if(this->state == LIST && !this->hasLevels) {
        this->selectedTime = std::min(this->selectedTime + deltaTimeMS, FIND_LEVELS_MS);
        if(this->selectedTime == FIND_LEVELS_MS)
            this->findLevels();
    } else if(this->state == COPYING)
        this->handleCopy(this->copy->step());
    else if(this->state == PLAYING) {
        this->game->update(deltaTimeMS);
        if(gameLeft && this->isSingle()) {
            gameLeft = false;
            this->returnCallBack(this->screenId, this->option);
        } else if(gameLeft) {
            bool saved = this->game->finishSave();
            delete this->game;
            this->game = NULL;
            this->openList();
            if(!saved)
                this->showMessage("The game could not be saved", true);
        }
    }
}

// The panel next to the list
void RomListScreen::drawDetails(Display *display) {
    const RomEntry &entry = this->entries[this->selected];
    const ScreenInfo &info = screenRegistry[isBuiltIn(entry) ? entry.fileNumber : findScreen(this->kind.id)];
    const int left = DETAILS_LEFT + 10, width = DISPLAY_WIDTH - 8 - 10 - left;
    drawPanel(display, Rect2(DETAILS_LEFT, LIST_TOP, DISPLAY_WIDTH - 8 - DETAILS_LEFT, 182), 9, false);
    menuSprite.drawSprite(display, menuItemFrames[info.icon], Vec2(left + (width - 48) / 2, LIST_TOP + 8));
    int y = drawWrappedText(display, normalFont, entry.title, left, LIST_TOP + 60, THEME_TEXT, width, 2);
    drawFittedText(display, smallFont, isBuiltIn(entry) ? "Built in" : entry.details[0] != 0 ? entry.details : "From the SD card", left, y, THEME_DIM, width);
    char text[16];
    const uint32_t best = isBuiltIn(entry) ? getHighScore(info.id) : 0;
    if(best > 0) {
        snprintf(text, sizeof(text), "%lu", (unsigned long)best);
        drawText(display, smallFont, "Best", left, LIST_TOP + 131, THEME_DIM);
        drawText(display, normalFont, text, left + width, LIST_TOP + 127, THEME_HIGHLIGHT, Align::RIGHT);
    }
    if(this->levelCount > 0) {
        // Dots show how many levels there are
        const int nameWidth = width - this->levelCount * 11 - 1;
        const bool fits = getTextWidth(normalFont, this->getLevelName()) <= nameWidth;
        drawFittedText(display, fits ? normalFont : smallFont, this->getLevelName(), left, LIST_TOP + (fits ? 151 : 154), THEME_TEXT, nameWidth);
        for (int i = 0; i < this->levelCount; i++)
            fillRoundRect(display, Rect2(left + width - (this->levelCount - i) * 11 + 3, LIST_TOP + 160, 8, 8), 4,
                i == this->level - 1 ? THEME_HIGHLIGHT : THEME_SELECTED);
    }
}

void RomListScreen::drawList(Display *display) {
    const bool hasPanel = this->kind.hasBuiltIn;
    const int right = hasPanel ? DETAILS_LEFT - 8 : DISPLAY_WIDTH - 8;
    // Keep the selected game in the middle, except near the ends
    int first = std::max(std::min(this->selected - ROWS / 2, this->count - ROWS), 0);
    for (int row = 0; row < ROWS && first + row < this->count; row++) {
        const RomEntry &entry = this->entries[first + row];
        const bool isSelected = first + row == this->selected;
        const int y = LIST_TOP + row * ROW_HEIGHT;
        int width = right - 8 - MARGIN;
        if(isSelected) {
            drawPanel(display, Rect2(8, y, right - 8, ROW_HEIGHT), 7, true);
            if(!hasPanel && entry.details[0] != 0) {
                const int detailsWidth = std::min(getTextWidth(smallFont, entry.details), 110);
                drawFittedText(display, smallFont, entry.details, right - 8 - detailsWidth, y + 4, THEME_INK, detailsWidth);
                width -= detailsWidth + 10;
            }
        }
        drawFittedText(display, normalFont, entry.title, MARGIN, y + 1, isSelected ? THEME_INK : THEME_DIM, width);
    }
    char position[24];
    snprintf(position, sizeof(position), "%d of %d", this->selected + 1, this->count);
    drawText(display, smallFont, this->cardNote != NULL ? this->cardNote : position, 268, 6, THEME_DIM, Align::RIGHT);
    if(hasPanel)
        this->drawDetails(display);
    if(this->levelCount > 0)
        drawKeyHints(display, {{"A", "Play"}, {"B", "Back"}, {"Left / Right", "Level"}});
    else
        drawKeyHints(display, {{"A", this->kind.program != NULL ? "Open" : "Play"}, {"B", "Back"}});
}

void RomListScreen::draw(Display *display) {
    if(this->state == PLAYING) {
        this->game->draw(display);
        return;
    }
    drawTitle(display, this->kind.name);
    const int middle = DISPLAY_WIDTH / 2;
    if(this->state == LIST)
        this->drawList(display);
    else if(this->state == MESSAGE) {
        drawMessage(display, this->message);
        if(this->cardProblem)
            drawKeyHints(display, {{"A", "Try again"}, {"B", "Back"}});
        else
            drawKeyHints(display, {{"A", "OK"}});
    } else {
        drawPanel(display, Rect2(20, 72, DISPLAY_WIDTH - 40, 100), 10, false);
        const int width = std::min(getTextWidth(normalFont, this->title), DISPLAY_WIDTH - 70);
        drawFittedText(display, normalFont, this->title, middle - width / 2, 84, THEME_TEXT, width);
        drawText(display, smallFont, this->kind.program != NULL ? "Copying the emulator to the console" : "Copying to the console", middle, 112, THEME_DIM, Align::CENTER);
        fillRoundRect(display, Rect2(50, 140, 220, 12), 6, THEME_BACKGROUND);
        fillRoundRect(display, Rect2(50, 140, 12 + 208 * this->copy->getPercent() / 100, 12), 6, THEME_HIGHLIGHT);
        drawKeyHints(display, {{"B", "Cancel"}});
    }
}

void RomListScreen::keyPressed(uint8_t key) {
    this->repeatCount = 0;
    if(this->state == PLAYING) {
        this->game->keyPressed(key);
        return;
    }
    bool back = key == KEY_SELECT || key == KEY_B;
    if(this->state == LIST) {
        if(key == KEY_UP || key == KEY_DOWN)
            this->move(key == KEY_UP ? -1 : 1);
        else if(key == KEY_LEFT || key == KEY_RIGHT) {
            this->findLevels();
            if(this->levelCount > 0)
                this->changeLevel(key == KEY_LEFT ? -1 : 1);
            else
                this->move(key == KEY_LEFT ? -ROWS : ROWS);
        }
        else if(key == KEY_A || key == KEY_START) {
            playSound(SOUND_SELECT);
            this->start();
        }
    } else if(this->state == COPYING && back && !this->isSingle()) {
        delete this->copy;
        this->copy = NULL;
        this->state = LIST;
        return;
    } else if(this->state == MESSAGE) {
        if(!this->cardProblem && (back || key == KEY_A)) {
            this->state = LIST;
            return;
        }
        if(key == KEY_A) {
            this->openList();
            return;
        }
    }
    if(back) {
        playSound(SOUND_CLICK);
        this->returnCallBack(this->screenId, this->option);
    }
}

void RomListScreen::keyReleased(uint8_t key) {
    if(this->state == PLAYING)
        this->game->keyReleased(key);
}

void RomListScreen::keyDown(uint8_t key) {
    if(this->state != LIST || (key != KEY_UP && key != KEY_DOWN))
        return;
    if(++this->repeatCount >= REPEAT_DELAY && this->repeatCount % REPEAT_INTERVAL == 0)
        this->move(key == KEY_UP ? -1 : 1);
}
