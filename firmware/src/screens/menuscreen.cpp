#include "screens/menuscreen.h"

#include <stdlib.h>
#include <algorithm>

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "engine/savedata.h"
#include "engine/sound.h"
#include "engine/theme.h"
#include "generated/largeSprite.h"
#include "generated/menuSprite.h"
#include "screens/registry.h"

#define ICON_MIDDLE 94
#define NEXT_DISTANCE 114 // From the middle of the screen to the icons beside it
#define FAR_DISTANCE 76 // And from there to the ones behind them

MenuScreen::MenuScreen(ReturnCallback rcb, HighScoreCallback hscb, uint8_t selected)
    : Screen(ScreenEnum::MENUSCREEN, rcb, hscb, 1), selected(selected < homeScreenCount ? selected : 0), position(this->selected * 256) {}

// The way from one place in the row to another. The row has no ends, so take the shorter one.
static int getOffset(int from, int to) {
    const int length = homeScreenCount * 256;
    const int offset = ((to - from) % length + length) % length;
    return offset > length / 2 ? offset - length : offset;
}

void MenuScreen::update(uint16_t deltaTimeMS) {
    const int offset = getOffset(this->position, this->selected * 256);
    int step = offset * std::min((int)deltaTimeMS, 60) / 75;
    if(abs(offset) <= 6)
        step = offset;
    this->position = (this->position + step + homeScreenCount * 256) % (homeScreenCount * 256);
}

static Color blend(Color from, Color to, uint8_t part) {
    from.mix(to, part);
    return from;
}

// Whether the game that was played last is still part of this firmware
static bool hasLastGame() {
    int8_t index = findScreen(getSettings().lastGame);
    return index >= 0 && screenRegistry[index].create != NULL;
}

void MenuScreen::draw(Display *display) {
    const ScreenInfo &current = screenRegistry[this->selected];
    const int middle = DISPLAY_WIDTH / 2;
    drawTitle(display, "GameTiger");
    // Rings in the color of the entry, as on the splash screen
    const Color accent(current.accent);
    const int radiuses[] = {76, 62};
    for (int i = 0; i < 2; i++)
        fillRoundRect(display, Rect2(middle - radiuses[i], ICON_MIDDLE - radiuses[i], 2 * radiuses[i], 2 * radiuses[i]), radiuses[i], blend(THEME_BACKGROUND, accent, i == 0 ? 45 : 110));
    // The ones in the middle are in front
    for (int distance : {2, 1, 0})
        for (int i = 0; i < homeScreenCount; i++) {
            const int offset = getOffset(this->position, i * 256), away = abs(offset);
            if((away + 128) / 256 != distance)
                continue;
            const int part = std::min(away, 256);
            const int shift = part * NEXT_DISTANCE / 256 + (away - part) * FAR_DISTANCE / 256;
            const int x = middle + (offset < 0 ? -shift : shift), size = 96 - 48 * part / 256;
            const int alpha = (screenRegistry[i].create == NULL ? 110 : 255) - part * 60 / 256;
            const Vec2 corner(x - size / 2, ICON_MIDDLE - size / 2);
            if(size == 48)
                menuSprite.drawSprite(display, menuItemFrames[screenRegistry[i].icon], corner, alpha);
            else
                largeSprite.drawSprite(display, largeItemFrames[screenRegistry[i].icon], Rect2(corner, Size2(size, size)), alpha);
        }
    drawText(display, largeFont, current.name, middle, 160, current.create == NULL ? THEME_DIM : THEME_TEXT, Align::CENTER);
    drawText(display, smallFont, current.create == NULL ? "Coming soon" : current.text, middle, 189, THEME_DIM, Align::CENTER);
    int x = middle - (homeScreenCount * 11 + 5) / 2;
    for (int i = 0; i < homeScreenCount; i++) {
        const int width = i == this->selected ? 14 : 6;
        fillRoundRect(display, Rect2(x, 210, width, 6), 3, i == this->selected ? THEME_HIGHLIGHT : THEME_SELECTED);
        x += width + 5;
    }
    if(this->showsMissing) {
        const char *name = screenRegistry[this->selected].name;
        drawDialog(display, Rect2(40, 74, 240, 92), 12);
        drawText(display, largeFont, name, DISPLAY_WIDTH / 2, 78, THEME_HIGHLIGHT, Align::CENTER);
        drawText(display, normalFont, "This does not work yet.", DISPLAY_WIDTH / 2, 113, THEME_TEXT, Align::CENTER);
        drawText(display, smallFont, "It will come with a later firmware.", DISPLAY_WIDTH / 2, 138, THEME_DIM, Align::CENTER);
        drawKeyHints(display, {{"A", "OK"}});
    } else if(hasLastGame())
        drawKeyHints(display, {{"A", "Open"}, {"Start", "Play the last game"}});
    else
        drawKeyHints(display, {{"A", "Open"}});
}

void MenuScreen::keyPressed(uint8_t key) {
    if(this->showsMissing) {
        this->showsMissing = false;
        playSound(SOUND_CLICK);
        return;
    }
    if(key == KEY_LEFT || key == KEY_UP || key == KEY_RIGHT || key == KEY_DOWN) {
        const int step = key == KEY_LEFT || key == KEY_UP ? homeScreenCount - 1 : 1;
        this->selected = (this->selected + step) % homeScreenCount;
        playSound(SOUND_CLICK);
    } else if(key == KEY_A) {
        const ScreenInfo &info = screenRegistry[this->selected];
        this->showsMissing = info.create == NULL;
        playSound(this->showsMissing ? SOUND_CLICK : SOUND_SELECT);
        if(!this->showsMissing)
            this->returnCallBack(info.id, 1);
    } else if(key == KEY_START && hasLastGame()) {
        playSound(SOUND_SELECT);
        this->returnCallBack(getSettings().lastGame, getSettings().lastOption);
    }
}
