#include "screens/splashscreen.h"

#include <algorithm>

#include "screens/menuassets.h"
#include "engine/common.h"
#include "engine/theme.h"
#include "generated/logoSprite.h"

#define DURATION_MS 2200
#define MIDDLE_Y 86

SplashScreen::SplashScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::SPLASHSCREEN, rcb, hscb, option) {}

void SplashScreen::update(uint16_t deltaTimeMS) {
    this->time += deltaTimeMS;
    if(this->time > DURATION_MS)
        this->returnCallBack(this->screenId, this->option);
}

// From 0 to 256 between two times, and slower towards the end
static int ease(int time, int start, int duration) {
    const int left = 256 - std::max(std::min((time - start) * 256 / duration, 256), 0);
    return 256 - left * left / 256;
}

static void drawCircle(Display *display, int radius, Color color) {
    if(radius > 0)
        fillRoundRect(display, Rect2(DISPLAY_WIDTH / 2 - radius, MIDDLE_Y - radius, 2 * radius, 2 * radius), radius, color);
}

void SplashScreen::draw(Display *display) {
    display->clear(THEME_BACKGROUND);
    // Rings in the colors of the panels open behind the tiger
    drawCircle(display, 82 * ease(this->time, 0, 700) / 256, Color(29, 32, 58));
    drawCircle(display, 70 * ease(this->time, 100, 700) / 256, THEME_PANEL);
    drawCircle(display, 58 * ease(this->time, 200, 700) / 256, THEME_SELECTED);
    const int tiger = ease(this->time, 250, 600), word = ease(this->time, 600, 500);
    logoSprite.drawSprite(display, tigerFrame, Vec2(DISPLAY_WIDTH / 2 - 64, MIDDLE_Y - 64 + (256 - tiger) / 12), tiger * 255 / 256);
    logoSprite.drawSprite(display, wordFrame, Vec2(DISPLAY_WIDTH / 2 - 118, 163 + (256 - word) / 20), word * 255 / 256);
}

// Any key goes on to the menu
void SplashScreen::keyPressed(uint8_t key) {
    this->returnCallBack(this->screenId, this->option);
}
