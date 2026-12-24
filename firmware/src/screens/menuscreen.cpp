#include "screens/menuscreen.h"

#include <stdio.h>
#include <stdlib.h>
#include <algorithm>

#include "drivers/keyboard.h"
#include "engine/assets.h"
#include "engine/common.h"
#include "engine/sound.h"
#include "engine/text.h"
#include "generated/menuSprite.h"
#include "screens/registry.h"

MenuScreen::MenuScreen(ReturnCallback rcb, HighScoreCallback hscb, uint8_t selectedItem, uint8_t option)
    : Screen(ScreenEnum::MENUSCREEN, rcb, hscb, option) {
    printf("[MenuScreen] loading...\n");
    this->currentMenuItem = selectedItem;
    this->selectedMenuItem = selectedItem;
    this->isAnimating = false;
    this->animationCounter = 0;
    // The option that was used last, if the screen has options
    this->currentOptionItem = std::max(std::min(option, screenRegistry[selectedItem].optionCount), (uint8_t)1);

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
        // Limit the step, so that a slow frame does not overflow the counter
        this->animationCounter += std::min(deltaTimeMS, (uint16_t)100) * this->menuItemGap / 300;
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
    for (int i = 0; i < screenCount; i++) {
        int posx = (i-this->currentMenuItem) * this->menuItemGap;
        if(isAnimating)
            posx += (this->currentMenuItem - this->selectedMenuItem) * this->animationCounter;
        int16_t deltaGap = (abs(posx) * 32) / this->menuItemGap;
        uint8_t alpha = 255 - (deltaGap * 4) - 1;
        uint8_t size = 96 - deltaGap;
        Rect2 itemRect = Rect2(posx + (DISPLAY_WIDTH - size)/2, (DISPLAY_HEIGHT - size)/2, size, size);
        menuSprite.drawSprite(display, menuItemFrames[screenRegistry[i].icon], itemRect, alpha);
    }
    if(!isAnimating) {
        const ScreenInfo &info = screenRegistry[this->currentMenuItem];
        drawTextCentered(display, info.name, 170, 2);
        if(this->currentOptionItem <= info.optionCount)
            drawTextCentered(display, info.options[this->currentOptionItem-1], 200);
    }
}

void MenuScreen::keyPressed(uint8_t key) {
    printf("Key Pressed: %c\n", KEY_NAMES[key]);
    if(this->isAnimating)
        return;

    if(key == KEY_RIGHT) {
        if(this->selectedMenuItem < screenCount-1) {
            this->selectedMenuItem++;
            playSound(SOUND_CLICK);
            this->isAnimating = true;
        }
    } else if (key == KEY_LEFT) {
        if(this->selectedMenuItem != 0) {
            this->selectedMenuItem--;
            playSound(SOUND_CLICK);
            this->isAnimating = true;
        }
    } else if (key == KEY_UP) {
        if(this->currentOptionItem > 1) {
            this->currentOptionItem--;
            playSound(SOUND_CLICK);
        }
    } else if (key == KEY_DOWN) {
        if(this->currentOptionItem < screenRegistry[this->currentMenuItem].optionCount) {
            this->currentOptionItem++;
            playSound(SOUND_CLICK);
        }
    } else if(key == KEY_A) {
        playSound(SOUND_SELECT);
        this->returnCallBack(screenRegistry[this->currentMenuItem].id, this->currentOptionItem);
    }
}
