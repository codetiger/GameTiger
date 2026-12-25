#include "screens/splashscreen.h"

#include <math.h>
#include <stdio.h>

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "engine/text.h"
#include "generated/logoSprite.h"

#define TILE_SIZE 20

SplashScreen::SplashScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::SPLASHSCREEN, rcb, hscb, option) {
    printf("[SplashScreen] loading...\n");
    this->imageAlpha = 0;
    this->accDeltaTimeMS = 0;
    this->totalDuration = 0;
    printf("[SplashScreen] Done\n");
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
    // A moving checkerboard
    const int left = -this->tileMoveX, top = -this->tileMoveY - 40;
    for (int y = 0; top + y * TILE_SIZE < DISPLAY_HEIGHT; y++)
        for (int x = 0; left + x * TILE_SIZE < DISPLAY_WIDTH; x++)
            display->fillRect(Rect2(left + x * TILE_SIZE, top + y * TILE_SIZE, TILE_SIZE, TILE_SIZE), (x + y) % 2 ? Color(158, 228, 254) : Color(135, 220, 255));
    uint16_t width = logoSprite.getSpriteWidth(tigerFrame);
    logoSprite.drawSprite(display, tigerFrame, Vec2((DISPLAY_WIDTH - width)/2, 56), this->imageAlpha);
    drawTextCentered(display, "GameTiger", 190, 2, this->imageAlpha);
}

void SplashScreen::keyPressed(uint8_t key) {
    printf("[SplashScreen] Key: %c\n", KEY_NAMES[key]);
}
