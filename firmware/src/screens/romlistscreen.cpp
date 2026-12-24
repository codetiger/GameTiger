#include "screens/romlistscreen.h"

#include <stdio.h>
#include <strings.h>
#include <algorithm>

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "engine/sound.h"
#include "engine/storage.h"
#include "engine/text.h"

#define ROWS 7
#define ROW_HEIGHT 22
#define LIST_TOP 44
#define MARGIN 24
#define MAX_GAMES 500
// A held key starts to repeat after the first number of keyDown calls
#define REPEAT_DELAY 16
#define REPEAT_INTERVAL 3

static bool gameLeft;
static void onGameLeft(int8_t, uint8_t) { gameLeft = true; }

RomListScreen::RomListScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::GAMEBOYSCREEN, rcb, hscb, option) {
    this->openList();
}

RomListScreen::~RomListScreen() {
    delete this->game;
    delete this->copy;
    this->closeList();
}

void RomListScreen::openList() {
    this->closeList();
    this->bgLayer = createCheckerboard(DISPLAY_WIDTH / 32, DISPLAY_HEIGHT / 16, 32, 16, Color(120, 160, 110), Color(110, 150, 102));
    this->state = LIST;

    StorageStatus status = openStorage();
    if(status != STORAGE_READY) {
        const char *texts[] = {"No SD card found", "Format the SD card as FAT32", "Cannot read the SD card"};
        this->showMessage(texts[status], true);
        return;
    }
    this->count = std::min(listRoms(NULL, 0), std::min(MAX_GAMES, (int)(getFreeMemory() / 2 / sizeof(RomEntry))));
    if(this->count == 0) {
        this->showMessage("No games in the folder roms", true);
        return;
    }
    this->entries = new RomEntry[this->count];
    this->count = std::min(this->count, listRoms(this->entries, this->count));
    // Not std::sort, as that can need more than the 4 KB of the stack
    auto isBefore = [](const RomEntry &a, const RomEntry &b) {
        int order = strcasecmp(a.title, b.title);
        return order != 0 ? order < 0 : strcasecmp(a.details, b.details) < 0;
    };
    std::make_heap(this->entries, this->entries + this->count, isBefore);
    std::sort_heap(this->entries, this->entries + this->count, isBefore);
    this->selected = std::max(std::min(this->selected, this->count - 1), 0);
}

void RomListScreen::closeList() {
    delete[] this->entries;
    this->entries = NULL;
    this->count = 0;
    delete this->bgLayer;
    this->bgLayer = NULL;
}

void RomListScreen::showMessage(const char *text, bool cardProblem) {
    this->state = MESSAGE;
    this->message = text;
    this->cardProblem = cardProblem;
}

void RomListScreen::move(int distance) {
    int next = std::max(std::min(this->selected + distance, this->count - 1), 0);
    if(next != this->selected)
        playSound(SOUND_CLICK);
    this->selected = next;
}

void RomListScreen::startCopy() {
    const RomEntry &entry = this->entries[this->selected];
    snprintf(this->title, sizeof(this->title), "%s", entry.title);
    this->state = COPYING;
    this->copy = new RomCopy();
    this->handleCopy(this->copy->open(entry));
}

void RomListScreen::handleCopy(RomCopy::Status status) {
    if(status == RomCopy::COPYING)
        return;
    delete this->copy;
    this->copy = NULL;
    switch(status) {
        case RomCopy::READY:
            if(GameBoyScreen::canSave(RomCopy::getRom()))
                this->play();
            else
                this->state = WARNING;
            break;
        case RomCopy::NOT_A_GAME: this->showMessage("This is not a Game Boy game", false); break;
        case RomCopy::INCOMPLETE: this->showMessage("The file is incomplete", false); break;
        case RomCopy::TOO_LARGE: this->showMessage("This game is too large", false); break;
        case RomCopy::FLASH_ERROR: this->showMessage("Cannot store the game", false); break;
        default: this->showMessage("Cannot read the SD card", true); break;
    }
}

void RomListScreen::play() {
    this->closeList();
    gameLeft = false;
    this->game = new GameBoyScreen(onGameLeft, this->highScoreCallBack, this->option, RomCopy::getRom());
    this->state = PLAYING;
}

void RomListScreen::update(uint16_t deltaTimeMS) {
    if(this->state == COPYING)
        this->handleCopy(this->copy->step());
    else if(this->state == PLAYING) {
        this->game->update(deltaTimeMS);
        if(gameLeft) {
            delete this->game;
            this->game = NULL;
            this->openList();
        }
    }
}

// Cuts off the end of a text that is too wide
static std::string_view fitText(std::string_view text, int width) {
    while(!text.empty() && alphanumfont.getTextWidth(text) > width)
        text.remove_suffix(1);
    return text;
}

void RomListScreen::drawList(Display *display) {
    drawTextCentered(display, "Games", 10, 2);
    // Keep the selected game in the middle, except near the ends
    int first = std::max(std::min(this->selected - ROWS / 2, this->count - ROWS), 0);
    for (int row = 0; row < ROWS && first + row < this->count; row++) {
        int y = LIST_TOP + row * ROW_HEIGHT;
        if(first + row == this->selected)
            display->fillRect(Rect2(16, y - 5, DISPLAY_WIDTH - 32, ROW_HEIGHT), BLACKCOLOR, 110);
        drawText(display, fitText(this->entries[first + row].title, DISPLAY_WIDTH - 2 * MARGIN), MARGIN, y);
    }
    char position[24];
    snprintf(position, sizeof(position), "%d of %d", this->selected + 1, this->count);
    int width = alphanumfont.getTextWidth(position);
    drawText(display, position, DISPLAY_WIDTH - MARGIN, 212, Align::RIGHT);
    drawText(display, fitText(this->entries[this->selected].details, DISPLAY_WIDTH - 2 * MARGIN - width - 12), MARGIN, 212);
}

void RomListScreen::draw(Display *display) {
    if(this->state == PLAYING) {
        this->game->draw(display);
        return;
    }
    display->clear(BLACKCOLOR);
    this->bgLayer->draw(display, 0, 0);
    if(this->state == LIST)
        this->drawList(display);
    else if(this->state == MESSAGE) {
        drawTextCentered(display, this->message, 92);
        drawTextCentered(display, this->cardProblem ? "Press A to try again" : "Press A to go back", 124);
        if(this->cardProblem)
            drawTextCentered(display, "Press Select to leave", 146);
    } else {
        drawTextCentered(display, fitText(this->title, DISPLAY_WIDTH - 2 * MARGIN), 70);
        if(this->state == WARNING) {
            drawTextCentered(display, "No space left for its saves", 100);
            drawTextCentered(display, "Press A to play without saving", 132);
            drawTextCentered(display, "Press Select to go back", 154);
        } else {
            drawTextCentered(display, "Copying to the console", 100);
            display->rect(Rect2(60, 126, 200, 14), WHITECOLOR);
            display->fillRect(Rect2(62, 128, 196 * this->copy->getPercent() / 100, 10), WHITECOLOR);
            drawTextCentered(display, "Press Select to cancel", 158);
        }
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
        else if(key == KEY_LEFT || key == KEY_RIGHT)
            this->move(key == KEY_LEFT ? -ROWS : ROWS);
        else if(key == KEY_A || key == KEY_START) {
            playSound(SOUND_SELECT);
            this->startCopy();
        }
    } else if(this->state == COPYING && back) {
        delete this->copy;
        this->copy = NULL;
        this->state = LIST;
        return;
    } else if(this->state == WARNING) {
        if(key == KEY_A)
            this->play();
        else if(back)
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
