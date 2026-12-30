#include "screens/menuscreen.h"

#include <stdlib.h>
#include <strings.h>
#include <algorithm>

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "engine/image.h"
#include "engine/savedata.h"
#include "engine/sound.h"
#include "engine/storage.h"
#include "engine/theme.h"
#include "generated/largeSprite.h"
#include "generated/menuSprite.h"

#define ICON_MIDDLE 94
#define NEXT_DISTANCE 114 // From the middle of the screen to the icons beside it
#define FAR_DISTANCE 76 // And from there to the ones behind them
#define LARGE_ICON_BYTES (APP_LARGE_ICON_SIZE * APP_LARGE_ICON_SIZE)

static const uint16_t appIconFrame[] = {0, 0, APP_ICON_SIZE, APP_ICON_SIZE};
static const uint16_t appLargeIconFrame[] = {0, 0, APP_LARGE_ICON_SIZE, APP_LARGE_ICON_SIZE};

MenuScreen::MenuScreen(ReturnCallback rcb, HighScoreCallback hscb, uint8_t selected)
    : Screen(ScreenEnum::MENUSCREEN, rcb, hscb, 1) {
    this->addItems();
    int index = 0;
    for (int i = this->itemCount - 1; i >= 0; i--)
        if(this->items[i].screen >= selected)
            index = i;
    const int last = this->findLastApp();
    if(selected == findScreen(APPSCREEN) && last >= 0)
        index = last;
    this->select(index);
    this->position = this->selected * 256;
}

MenuScreen::~MenuScreen() {
    delete this->copy;
    delete[] this->largeIcon;
    delete[] this->apps;
}

// The entries of the registry, and the programs on the card in the place of APPSCREEN, by name
void MenuScreen::addItems() {
    const int appScreen = findScreen(APPSCREEN);
    if(appScreen >= 0 && appScreen < homeScreenCount && openStorage() == STORAGE_READY)
        this->apps = findApps(std::min((int)MAX_MENU_APPS, (int)(getFreeMemory() / 2 / sizeof(MenuApp))), this->appCount);
    for (int i = 0; i < homeScreenCount && i < MAX_HOME_SCREENS; i++) {
        if(i != appScreen) {
            this->items[this->itemCount++] = {(int8_t)i, -1};
            continue;
        }
        const int first = this->itemCount;
        for (int app = 0; app < this->appCount; app++) {
            int at = this->itemCount++;
            for (; at > first && strcasecmp(this->apps[this->items[at - 1].app].name, this->apps[app].name) > 0; at--)
                this->items[at] = this->items[at - 1];
            this->items[at] = {(int8_t)i, (int8_t)app};
        }
    }
}

// Also reads the large icon of a program, which only the selected one needs
void MenuScreen::select(int index) {
    this->selected = this->itemCount > 0 ? (index % this->itemCount + this->itemCount) % this->itemCount : 0;
    const int app = this->itemCount > 0 ? this->items[this->selected].app : -1;
    if(app < 0 || app == this->largeApp)
        return;
    if(this->largeIcon == NULL)
        this->largeIcon = new uint8_t[LARGE_ICON_BYTES];
    this->largeApp = readLargeIcon(this->apps[app], this->largeIcon) ? app : -1;
}

// The entry of the program that was played last, or -1
int MenuScreen::findLastApp() const {
    const Settings &settings = getSettings();
    for (int i = 0; settings.lastGame == APPSCREEN && i < this->itemCount; i++)
        if(this->items[i].app >= 0 && this->apps[this->items[i].app].id == settings.lastTitle)
            return i;
    return -1;
}

// Whether the game that was played last is still part of this firmware, or on the card
bool MenuScreen::hasLastGame() const {
    const uint8_t lastGame = getSettings().lastGame;
    if(lastGame == APPSCREEN) {
        const int last = this->findLastApp();
        return last >= 0 && this->apps[this->items[last].app].status == RomCopy::READY;
    }
    const int8_t index = findScreen(lastGame);
    return index >= 0 && screenRegistry[index].create != NULL;
}

// Copies the program to the flash, unless it is already there, and then opens the screen with its keys
void MenuScreen::startApp(int index) {
    const MenuApp &app = this->apps[this->items[index].app];
    if(app.status != RomCopy::READY) {
        this->problem = app.status;
        return;
    }
    Settings settings = getSettings();
    settings.lastGame = APPSCREEN;
    settings.lastOption = 1;
    settings.lastTitle = app.id;
    saveSettings(settings);
    this->copy = new RomCopy(appFormat);
    this->handleCopy(this->copy->open(app.file));
}

void MenuScreen::handleCopy(RomCopy::Status status) {
    if(status == RomCopy::COPYING)
        return;
    delete this->copy;
    this->copy = NULL;
    if(status == RomCopy::READY)
        this->returnCallBack(APPSCREEN, 1);
    else
        this->problem = status;
}

// The way from one place in the row to another. The row has no ends, so take the shorter one.
int MenuScreen::getOffset(int from, int to) const {
    const int length = std::max((int)this->itemCount, 1) * 256;
    const int offset = ((to - from) % length + length) % length;
    return offset > length / 2 ? offset - length : offset;
}

void MenuScreen::update(uint16_t deltaTimeMS) {
    if(this->copy != NULL)
        this->handleCopy(this->copy->step());
    const int offset = this->getOffset(this->position, this->selected * 256);
    int step = offset * std::min((int)deltaTimeMS, 60) / 75;
    if(abs(offset) <= 6)
        step = offset;
    const int length = std::max((int)this->itemCount, 1) * 256;
    this->position = (this->position + step + length) % length;
}

static Color blend(Color from, Color to, uint8_t part) {
    from.mix(to, part);
    return from;
}

// The square side of an icon is size, around the point x and ICON_MIDDLE
void MenuScreen::drawIcon(Display *display, const Item &item, int x, int size, int alpha) {
    const Vec2 corner(x - size / 2, ICON_MIDDLE - size / 2);
    const Rect2 area(corner, Size2(size, size));
    if(item.app < 0) {
        const uint8_t icon = screenRegistry[item.screen].icon;
        if(size == 48)
            menuSprite.drawSprite(display, menuItemFrames[icon], corner, alpha);
        else
            largeSprite.drawSprite(display, largeItemFrames[icon], area, alpha);
        return;
    }
    const MenuApp &app = this->apps[item.app];
    if(app.status != RomCopy::READY) {
        // A file that is not a program for this firmware: an empty sign
        const int inset = size / 6;
        fillRoundRect(display, Rect2(corner.x + inset, corner.y + inset, size - 2 * inset, size - 2 * inset), size / 6, blend(THEME_BACKGROUND, THEME_SELECTED, alpha));
        const Font &font = size > 64 ? largeFont : normalFont;
        drawText(display, font, "?", x, ICON_MIDDLE - font.height / 2, blend(THEME_BACKGROUND, THEME_DIM, alpha), Align::CENTER);
    } else if(size > APP_ICON_SIZE && item.app == this->largeApp)
        Image(Size2(APP_LARGE_ICON_SIZE, APP_LARGE_ICON_SIZE), app.palette, app.alphas, this->largeIcon, appLargeIconFrame).drawSprite(display, 0, area, alpha);
    else
        Image(Size2(APP_ICON_SIZE, APP_ICON_SIZE), app.palette, app.alphas, app.icon, appIconFrame).drawSprite(display, 0, area, alpha);
}

void MenuScreen::draw(Display *display) {
    const int middle = DISPLAY_WIDTH / 2;
    drawTitle(display, "GameTiger");
    if(this->itemCount == 0)
        return;
    const Item &current = this->items[this->selected];
    const ScreenInfo &info = screenRegistry[current.screen];
    const MenuApp *app = current.app >= 0 ? &this->apps[current.app] : NULL;
    const bool works = app != NULL ? app->status == RomCopy::READY : info.create != NULL;
    // Rings in the color of the entry, as on the splash screen
    const Color accent(app != NULL ? app->accent : info.accent);
    const int radiuses[] = {76, 62};
    for (int i = 0; i < 2; i++)
        fillRoundRect(display, Rect2(middle - radiuses[i], ICON_MIDDLE - radiuses[i], 2 * radiuses[i], 2 * radiuses[i]), radiuses[i], blend(THEME_BACKGROUND, accent, i == 0 ? 45 : 110));
    // The ones in the middle are in front
    for (int distance : {2, 1, 0})
        for (int i = 0; i < this->itemCount; i++) {
            const int offset = this->getOffset(this->position, i * 256), away = abs(offset);
            if((away + 128) / 256 != distance)
                continue;
            const Item &item = this->items[i];
            const int part = std::min(away, 256);
            const int shift = part * NEXT_DISTANCE / 256 + (away - part) * FAR_DISTANCE / 256;
            const bool isReady = item.app >= 0 ? this->apps[item.app].status == RomCopy::READY : screenRegistry[item.screen].create != NULL;
            this->drawIcon(display, item, middle + (offset < 0 ? -shift : shift), 96 - 48 * part / 256, (isReady ? 255 : 110) - part * 60 / 256);
        }
    drawText(display, largeFont, app != NULL ? app->name : info.name, middle, 160, works ? THEME_TEXT : THEME_DIM, Align::CENTER);
    const char *text = app != NULL ? (works ? app->text : "Cannot start") : works ? info.text : "Coming soon";
    if(this->copy != NULL) {
        drawText(display, smallFont, "Copying to the console", middle, 189, THEME_DIM, Align::CENTER);
        fillRoundRect(display, Rect2(middle - 80, 210, 160, 6), 3, THEME_SELECTED);
        fillRoundRect(display, Rect2(middle - 80, 210, 6 + 154 * this->copy->getPercent() / 100, 6), 3, THEME_HIGHLIGHT);
        drawKeyHints(display, {{"B", "Cancel"}});
        return;
    }
    drawText(display, smallFont, text, middle, 189, THEME_DIM, Align::CENTER);
    int x = middle - (this->itemCount * 11 + 5) / 2;
    for (int i = 0; i < this->itemCount; i++) {
        const int width = i == this->selected ? 14 : 6;
        fillRoundRect(display, Rect2(x, 210, width, 6), 3, i == this->selected ? THEME_HIGHLIGHT : THEME_SELECTED);
        x += width + 5;
    }
    if(this->showsMissing) {
        drawDialog(display, Rect2(40, 74, 240, 92), 12);
        drawText(display, largeFont, info.name, middle, 78, THEME_HIGHLIGHT, Align::CENTER);
        drawText(display, normalFont, "This does not work yet.", middle, 113, THEME_TEXT, Align::CENTER);
        drawText(display, smallFont, "It will come with a later firmware.", middle, 138, THEME_DIM, Align::CENTER);
        drawKeyHints(display, {{"A", "OK"}});
    } else if(this->problem != RomCopy::READY)
        this->drawProblem(display);
    else if(this->hasLastGame())
        drawKeyHints(display, {{"A", "Open"}, {"Start", "Play the last game"}});
    else
        drawKeyHints(display, {{"A", "Open"}});
}

// Why a program cannot start
void MenuScreen::drawProblem(Display *display) {
    const char *lines[2] = {"Cannot read the SD card.", "Is it still there?"};
    switch(this->problem) {
        case RomCopy::NOT_A_GAME: lines[0] = "This is not a program"; lines[1] = "for GameTiger."; break;
        case RomCopy::NOT_SUPPORTED: lines[0] = "It does not fit this firmware."; lines[1] = "Update both to their latest versions."; break;
        case RomCopy::INCOMPLETE: lines[0] = "The file is incomplete."; lines[1] = "Copy it to the SD card again."; break;
        case RomCopy::TOO_LARGE: lines[0] = "The program is too large."; lines[1] = "It does not fit into the flash."; break;
        case RomCopy::FLASH_ERROR: lines[0] = "Cannot store the program."; lines[1] = "Please try again."; break;
        default: break;
    }
    const int middle = DISPLAY_WIDTH / 2;
    const Item &current = this->items[this->selected];
    drawDialog(display, Rect2(20, 74, DISPLAY_WIDTH - 40, 92), 12);
    drawText(display, largeFont, current.app >= 0 ? this->apps[current.app].name : "", middle, 78, THEME_HIGHLIGHT, Align::CENTER);
    drawText(display, normalFont, lines[0], middle, 113, THEME_TEXT, Align::CENTER);
    drawText(display, smallFont, lines[1], middle, 138, THEME_DIM, Align::CENTER);
    drawKeyHints(display, {{"A", "OK"}});
}

void MenuScreen::keyPressed(uint8_t key) {
    if(this->copy != NULL) {
        if(key == KEY_B || key == KEY_SELECT) {
            delete this->copy;
            this->copy = NULL;
            playSound(SOUND_CLICK);
        }
        return;
    }
    if(this->showsMissing || this->problem != RomCopy::READY) {
        this->showsMissing = false;
        this->problem = RomCopy::READY;
        playSound(SOUND_CLICK);
        return;
    }
    if(this->itemCount == 0)
        return;
    if(key == KEY_LEFT || key == KEY_UP || key == KEY_RIGHT || key == KEY_DOWN) {
        this->select(this->selected + (key == KEY_LEFT || key == KEY_UP ? -1 : 1));
        playSound(SOUND_CLICK);
    } else if(key == KEY_A) {
        const Item &item = this->items[this->selected];
        if(item.app >= 0) {
            playSound(SOUND_SELECT);
            this->startApp(this->selected);
            return;
        }
        const ScreenInfo &info = screenRegistry[item.screen];
        this->showsMissing = info.create == NULL;
        playSound(this->showsMissing ? SOUND_CLICK : SOUND_SELECT);
        if(!this->showsMissing)
            this->returnCallBack(info.id, 1);
    } else if(key == KEY_START && this->hasLastGame()) {
        playSound(SOUND_SELECT);
        const int last = this->findLastApp();
        if(last >= 0) {
            this->select(last);
            this->startApp(last);
        } else
            this->returnCallBack(getSettings().lastGame, getSettings().lastOption);
    }
}
