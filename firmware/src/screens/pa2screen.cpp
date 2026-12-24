#include "screens/pa2screen.h"

#include "generated/allGameAlphaSprite.h"
#include "generated/allGameSprite.h"
#include "generated/pa2levels.h"

// Sprite that marks a tile as empty
#define EMPTY_TILE 24

void PixelAdventureScreen::onStart() {
    this->loadLevel(this->option-1);
}

void PixelAdventureScreen::loadLevel(uint8_t level) {
    // Free the old level first, as there may not be enough memory for both
    this->level.reset();
    this->level.reset(new Level());
    this->level->setBGLayer(&allGameSprite, bgFrames[randomInt(7)], false);

    uint8_t xCount = terrainSizes[level*2 + 0];
    uint8_t yCount = terrainSizes[level*2 + 1];
    uint16_t *levelMap = new uint16_t[xCount*yCount];
    uint16_t terrainStartIndex = 0, fruitStartIndex = 0, enemyStartIndex = 0;
    for (uint8_t i = 0; i < level; i++) {
        terrainStartIndex += terrainSizes[i*2 + 0] * terrainSizes[i*2 + 1];
        fruitStartIndex += fruitCounts[i];
        enemyStartIndex += enemyCounts[i];
    }
    
    for (int i = terrainStartIndex; i < terrainStartIndex + xCount*yCount; i++)
        // Cells without a tile are 0 in the map
        levelMap[i-terrainStartIndex] = terrainIndex[i] > 0 ? terrainFrames[terrainIndex[i]-1] : EMPTY_TILE;
    this->level->setGameLayer(&allGameSprite, xCount, yCount, levelMap, EMPTY_TILE);

    for (int i = fruitStartIndex; i < fruitStartIndex+fruitCounts[level]; i++) {
        const uint16_t *anim = AppleAnimSeq;
        switch (fruitIndex[i]) {
        case 1:anim = BananasAnimSeq;break;
        case 2:anim = CherriesAnimSeq;break;
        case 3:anim = KiwiAnimSeq;break;
        case 4:anim = MelonAnimSeq;break;
        case 5:anim = OrangeAnimSeq;break;
        case 6:anim = PineappleAnimSeq;break;
        case 7:anim = StrawberryAnimSeq;break;
        }
        GameItem item;
        item.state = IDLE;
        item.movementType = STATIC_MT;
        item.type = FRIEND;
        item.x = fruitPos[i*2 + 0];
        item.y = fruitPos[i*2 + 1];
        item.width = allGameAlphaSprite.getSpriteWidth(anim[0]);
        item.height = allGameAlphaSprite.getSpriteHeight(anim[0]);
        item.sprite = &allGameAlphaSprite;
        item.numIdleFrames = 17;
        item.idleSeq = anim;
        item.numHitFrames = 6;
        item.hitSeq = CollectedAnimSeq;
        item.curFrameIndex = 0;
        this->level->addGameItem(item);
    }

    for (int i = enemyStartIndex; i < enemyStartIndex+enemyCounts[level]; i++) {
        GameItem item;
        item.state = IDLE;
        item.movementType = HORIZONTAL_MT;
        item.type = ENEMY;
        item.x = enemyPos[i*2 + 0];
        item.y = enemyPos[i*2 + 1];
        item.minAxis = enemyLimits[i*2 + 0];
        item.maxAxis = enemyLimits[i*2 + 1];
        item.sprite = &allGameAlphaSprite;
        
        switch (enemyIndex[i]) {
        case 0: 
            item.speed = 2;
            item.numIdleFrames = 14; 
            item.idleSeq = mushroomIdleAnimSeq;
            item.numRunFrames = 16;
            item.runSeq = mushroomRunAnimSeq;
            item.numHitFrames = 5;
            item.hitSeq = mushroomHitAnimSeq;
            break;
        case 1: 
            item.speed = 8;
            item.numIdleFrames = 11; 
            item.idleSeq = rinoIdleAnimSeq;
            item.numRunFrames = 6;
            item.runSeq = rinoRunAnimSeq;
            item.numHitFrames = 5;
            item.hitSeq = rinoHitAnimSeq;
            break;
        }
        item.width = allGameAlphaSprite.getSpriteWidth(item.idleSeq[0]);
        item.height = allGameAlphaSprite.getSpriteHeight(item.idleSeq[0]);
        item.curFrameIndex = 0;
        this->level->addGameItem(item);
    }

    this->level->hero.x = heroPos[level*2 + 0];
    this->level->hero.y = heroPos[level*2 + 1];
    this->level->hero.width = allGameAlphaSprite.getSpriteWidth(heroIdleAnimSeq[0]);
    this->level->hero.height = allGameAlphaSprite.getSpriteHeight(heroIdleAnimSeq[0]);
    this->level->hero.sprite = &allGameAlphaSprite;
    this->level->hero.numStandingFrames = 11;
    this->level->hero.numHurtFrames = 7;
    this->level->hero.numWalkFrames = 12;
    this->level->hero.jumpFrame = heroJumpFrame;
    this->level->hero.fallFrame = heroFallFrame;
    this->level->hero.numDoubleJumpFrames = 7;
    this->level->hero.direction = false;
    this->level->hero.standingSeq = heroIdleAnimSeq;
    this->level->hero.hurtSeq = heroHitAnimSeq;
    this->level->hero.walkSeq = heroRunAnimSeq;
    this->level->hero.doubleJumpSeq = heroDoubleJumpAnimSeq;
    this->level->hero.curFrameIndex = 0;
    this->level->hero.state = STANDING;
    this->level->start();
}

void PixelAdventureScreen::onUpdate(uint16_t deltaTimeMS) {
    this->level->update(deltaTimeMS);
    if(this->level->isHeroLost())
        this->gameOver();
}

void PixelAdventureScreen::onDraw(Display *display) {
    this->level->draw(display);
}

void PixelAdventureScreen::onKey(uint8_t key) {
    if(key == KEY_B)
        this->pause();
    else
        this->level->keyPressed(key);
}

void PixelAdventureScreen::onKeyHeld(uint8_t key) {
    this->level->keyDown(key);
}

void PixelAdventureScreen::onKeyReleased(uint8_t key) {
    this->level->keyReleased(key);
}
