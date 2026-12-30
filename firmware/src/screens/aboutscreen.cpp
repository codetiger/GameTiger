#include "screens/aboutscreen.h"

#include "drivers/keyboard.h"
#include "screens/menuassets.h"
#include "engine/common.h"
#include "engine/theme.h"
#include "generated/logoSprite.h"

#define LOGO_HEIGHT 136
#define SECTION_GAP 22
#define KEY_DISTANCE 4 // That a held key moves the text in each frame

AboutScreen::AboutScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::ABOUTSCREEN, rcb, hscb, option), textTop(CONTENT_TOP) {}

int AboutScreen::getTextHeight() {
    int height = LOGO_HEIGHT;
    for (auto &section : aboutText) {
        height += largeFont.height + SECTION_GAP;
        for (int i = 1; i < LINES && section[i] != NULL; i++)
            height += normalFont.height;
    }
    return height;
}

void AboutScreen::scroll(int distance) {
    const int first = CONTENT_TOP - getTextHeight();
    int top = this->textTop - distance;
    if(top < first)
        top = CONTENT_BOTTOM;
    else if(top > CONTENT_BOTTOM)
        top = first;
    this->textTop = top;
}

void AboutScreen::update(uint16_t deltaTimeMS) {
    // Moves by one pixel every 33 ms
    this->scrollTime += deltaTimeMS;
    this->scroll(this->scrollTime / 33);
    this->scrollTime %= 33;
}

void AboutScreen::draw(Display *display) {
    const int middle = DISPLAY_WIDTH / 2;
    display->clear(THEME_BACKGROUND);
    int y = this->textTop;
    logoSprite.drawSprite(display, tigerFrame, Vec2(middle - logoSprite.getSpriteWidth(tigerFrame) / 2, y));
    y += LOGO_HEIGHT;
    for (auto &section : aboutText) {
        drawText(display, largeFont, section[0], middle, y, THEME_HIGHLIGHT, Align::CENTER);
        y += largeFont.height;
        // Smaller if one of the lines is too long
        bool fits = true;
        for (int i = 1; i < LINES && section[i] != NULL; i++)
            fits = fits && getTextWidth(normalFont, section[i]) <= DISPLAY_WIDTH - 16;
        for (int i = 1; i < LINES && section[i] != NULL; i++) {
            drawText(display, fits ? normalFont : smallFont, section[i], middle, y, THEME_TEXT, Align::CENTER);
            y += normalFont.height;
        }
        y += SECTION_GAP;
    }
    // Over the text that leaves the space between the bars
    display->fillRect(Rect2(0, 0, DISPLAY_WIDTH, CONTENT_TOP), THEME_BACKGROUND);
    drawText(display, normalFont, "About", 12, 3, THEME_TEXT);
    drawKeyHints(display, {{"B", "Back"}, {"Up / Down", "Move"}});
}

void AboutScreen::keyPressed(uint8_t key) {
    if(key == KEY_SELECT || key == KEY_B)
        this->returnCallBack(this->screenId, this->option);
}

void AboutScreen::keyDown(uint8_t key) {
    if(key == KEY_UP || key == KEY_DOWN)
        this->scroll(key == KEY_UP ? -KEY_DISTANCE : KEY_DISTANCE);
}
