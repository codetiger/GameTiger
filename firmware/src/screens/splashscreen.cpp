#include "screens/splashscreen.h"

#include <math.h>
#include <stdio.h>

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "generated/logoSprite.h"

SplashScreen::SplashScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::SPLASHSCREEN, rcb, hscb, option) {
    printf("[SplashScreen] loading...\n");
    this->imageAlpha = 0;
    this->accDeltaTimeMS = 0;
    this->totalDuration = 0;

    uint16_t tileWidth = 20, tileHeight = 20;
    uint8_t xCount = 4 + (DISPLAY_WIDTH / tileWidth);
    uint8_t yCount = 4 + (DISPLAY_HEIGHT / tileHeight);
    this->bgLayer = createCheckerboard(xCount, yCount, tileWidth, tileHeight, Color(158, 228, 254), Color(135, 220, 255));
    printf("[SplashScreen] Done\n");
}

SplashScreen::~SplashScreen() {
    printf("[SplashScreen] Destructing\n");
    delete this->bgLayer;
}

void SplashScreen::update(uint16_t deltaTimeMS) {
    this->totalDuration += deltaTimeMS;
    if(this->totalDuration > 3000) {
        this->returnCallBack(this->screenId, this->option);
        return;
    }

    this->accDeltaTimeMS += deltaTimeMS;
    uint8_t frameQuotient = accDeltaTimeMS / 16;
    this->accDeltaTimeMS -= 16 * frameQuotient;

    this->tileMoveX += frameQuotient;
    if(this->tileMoveX >= 80)
        this->tileMoveX = 0;
    this->tileMoveY = 40 * sin(this->tileMoveX * 2 * M_PI / 80);
    if(this->imageAlpha < 255 - frameQuotient * 3)
        this->imageAlpha += frameQuotient * 3;
}

void SplashScreen::draw(Display *display) {
    this->bgLayer->draw(display, this->tileMoveX, this->tileMoveY+40);
    uint16_t width = logoSprite.getSpriteWidth(tigerFrame);
    logoSprite.drawSprite(display, tigerFrame, Vec2((DISPLAY_WIDTH - width)/2, 56), this->imageAlpha);
    std::string title = "GameTiger";
    width = alphanumfont.getTextWidth(title, 2);
    alphanumfont.drawText(display, title, Vec2((DISPLAY_WIDTH - width)/2, 190), this->imageAlpha, 2);
}

void SplashScreen::keyPressed(uint8_t key) {
    printf("[SplashScreen] Key: %c\n", KEY_NAMES[key]);
}
