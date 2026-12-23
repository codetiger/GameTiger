#include "screens/menuscreen.h"

#include <stdio.h>
#include <stdlib.h>

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "generated/menuSprite.h"

MenuScreen::MenuScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::MENUSCREEN, rcb, hscb, option) {
    printf("[MenuScreen] loading...\n");
    this->currentMenuItem = highscore;
    this->selectedMenuItem = highscore;
    this->isAnimating = false;
    this->animationCounter = 0;
    this->currentOptionItem = 1;

    uint16_t tileWidth = 40, tileHeight = 40;
    uint8_t xCount = (DISPLAY_WIDTH / tileWidth);
    uint8_t yCount = (DISPLAY_HEIGHT / tileHeight);
    this->bgLayer = createCheckerboard(xCount, yCount, tileWidth, tileHeight, Color(253, 201, 48), Color(252, 183, 35));
    printf("[MenuScreen] Done\n");
}

MenuScreen::~MenuScreen() {
    printf("[MenuScreen] Destructing\n");
    delete this->bgLayer;
}

void MenuScreen::update(uint16_t deltaTimeMS) {
    if(this->isAnimating) {
        this->animationCounter += 16;
        if(this->animationCounter > this->menuItemGap) {
            this->animationCounter = 0;
            this->isAnimating = false;
            this->currentMenuItem = this->selectedMenuItem;
            this->currentOptionItem = 1;
        }
    }
}

void MenuScreen::draw(Display *display) {
    this->bgLayer->draw(display, 0, 0);
    for (int i = 0; i < menuCount; i++) {
        int posx = (i-this->currentMenuItem) * this->menuItemGap;
        if(isAnimating)
            posx += (this->currentMenuItem - this->selectedMenuItem) * this->animationCounter;
        int16_t deltaGap = (abs(posx) * 32) / this->menuItemGap;
        uint8_t alpha = 255 - (deltaGap * 4) - 1;
        uint8_t size = 96 - deltaGap;
        Rect2 itemRect = Rect2(posx + (DISPLAY_WIDTH - size)/2, (DISPLAY_HEIGHT - size)/2, size, size);
        menuSprite.drawSprite(display, menuItemFrames[i], itemRect, alpha);
    }
    if(!isAnimating) {
        uint16_t width = alphanumfont.getTextWidth(this->menuItemNames[this->currentMenuItem][0], 2);
        alphanumfont.drawText(display, this->menuItemNames[this->currentMenuItem][0], Vec2((DISPLAY_WIDTH - width)/2, 170), 255, 2);
        if(this->menuItemNames[this->currentMenuItem][this->currentOptionItem].length() > 0) {
            std::string option = this->menuItemNames[this->currentMenuItem][this->currentOptionItem];
            width = alphanumfont.getTextWidth(option);
            alphanumfont.drawText(display, option, Vec2((DISPLAY_WIDTH - width)/2, 200));
        }
    }
}

void MenuScreen::keyPressed(uint8_t key) {
    printf("Key Pressed: %c\n", KEY_NAMES[key]);
    if(this->isAnimating)
        return;

    if(key == KEY_RIGHT) {
        if(this->selectedMenuItem < this->menuCount-1) {
            this->selectedMenuItem++;
            this->isAnimating = true;
        }
    } else if (key == KEY_LEFT) {
        if(this->selectedMenuItem != 0) {
            this->selectedMenuItem--;
            this->isAnimating = true;
        }
    } else if (key == KEY_UP) {
        if(!isAnimating && this->menuItemNames[this->currentMenuItem][this->currentOptionItem-1].length() > 0 && this->currentOptionItem > 1)
            this->currentOptionItem--;
    } else if (key == KEY_DOWN) {
        if(!isAnimating && this->menuItemNames[this->currentMenuItem][this->currentOptionItem+1].length() > 0 && this->currentOptionItem < 6)
            this->currentOptionItem++;
    } else if(key == KEY_A) {
        this->returnCallBack(this->currentMenuItem+2, this->currentOptionItem);
    }
}
