#include "screens/menuscreen.h"

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "engine/savedata.h"
#include "engine/sound.h"
#include "engine/theme.h"
#include "generated/menuSprite.h"
#include "screens/registry.h"

#define COLUMNS 3
#define TILE_WIDTH 96
#define TILE_HEIGHT 90
#define GAP 6

MenuScreen::MenuScreen(ReturnCallback rcb, HighScoreCallback hscb, uint8_t selected)
    : Screen(ScreenEnum::MENUSCREEN, rcb, hscb, 1), selected(selected < homeScreenCount ? selected : 0) {}

// Whether the game that was played last is still part of this firmware
static bool hasLastGame() {
    int8_t index = findScreen(getSettings().lastGame);
    return index >= 0 && screenRegistry[index].create != NULL;
}

void MenuScreen::draw(Display *display) {
    drawTitle(display, "GameTiger");
    const int left = (DISPLAY_WIDTH - COLUMNS * TILE_WIDTH - (COLUMNS - 1) * GAP) / 2;
    for (int i = 0; i < homeScreenCount; i++) {
        const ScreenInfo &info = screenRegistry[i];
        const bool isMissing = info.create == NULL;
        const int x = left + i % COLUMNS * (TILE_WIDTH + GAP), y = CONTENT_TOP + i / COLUMNS * (TILE_HEIGHT + GAP);
        const int middle = x + TILE_WIDTH / 2;
        drawPanel(display, Rect2(x, y, TILE_WIDTH, TILE_HEIGHT), 9, i == this->selected);
        menuSprite.drawSprite(display, menuItemFrames[info.icon], Vec2(middle - 24, y + 5), (uint8_t)(isMissing ? 90 : 255));
        drawText(display, normalFont, info.name, middle, y + 51, isMissing ? THEME_DIM : THEME_TEXT, Align::CENTER);
        drawText(display, smallFont, isMissing ? "Coming soon" : info.text, middle, y + 70, THEME_DIM, Align::CENTER);
    }
    if(this->showsMissing) {
        const char *name = screenRegistry[this->selected].name;
        drawPanel(display, Rect2(40, 74, 240, 92), 10, true);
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
    int next = this->selected;
    if(key == KEY_LEFT && next % COLUMNS > 0)
        next--;
    else if(key == KEY_RIGHT && next % COLUMNS < COLUMNS - 1)
        next++;
    else if(key == KEY_UP)
        next -= COLUMNS;
    else if(key == KEY_DOWN)
        next += COLUMNS;
    if(next != this->selected && next >= 0 && next < homeScreenCount) {
        this->selected = next;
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
