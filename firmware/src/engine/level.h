#ifndef _GAME_TIGER_LEVEL_H
#define _GAME_TIGER_LEVEL_H

#include <stdint.h>
#include <vector>

#include "engine/common.h"
#include "engine/tilemap.h"

enum GameItemState {IDLE, MOVING, HIT, DISAPPEAR};
enum GameItemMoveType {STATIC_MT, HORIZONTAL_MT};
enum GameItemType {FRIEND, ENEMY};

struct GameItem {
    uint8_t width, height;
    uint8_t speed;
    Image *sprite;
    GameItemType type;
    GameItemMoveType movementType;
    GameItemState state;
    uint8_t numIdleFrames, numHitFrames, numRunFrames;
    const uint16_t *idleSeq, *hitSeq, *runSeq;

    bool direction;
    uint8_t curFrameIndex;
    uint16_t x, y, minAxis, maxAxis;
    uint16_t prevX, prevY;
};

enum HeroState {STANDING, WALKING, JUMPING, DOUBLEJUMPING, FALLING, HURT};

struct Hero {
    uint8_t width, height;
    Image *sprite;
    HeroState state;
    uint8_t numStandingFrames, numHurtFrames, numWalkFrames, jumpFrame, fallFrame, numDoubleJumpFrames;
    const uint16_t *standingSeq, *hurtSeq, *walkSeq, *doubleJumpSeq;

    bool direction;
    uint8_t curFrameIndex, inertia;
    uint16_t x, y;
    uint16_t prevX, prevY;
};

class Level {
private:
    TileMap *bgLayer, *gameLayer;
    uint8_t bgScroll, bgMaxScroll;
    bool isHorizontalScroll;
    int16_t gameScrollX, gameScrollY;

    // The game moves in fixed steps. Frames in between show positions between
    // the last two steps.
    static constexpr uint16_t STEP_MS = 52;
    uint16_t stepTime;
    std::vector<GameItem> gameItems;

    const uint8_t JUMPINERTIA = 6;

    bool checkGameItemCollision(GameItem &item);
    void updateHeroCollision();
    bool checkHeroMovable(uint8_t direction, int8_t delta);
    void updateGameItem(GameItem &gi);
    void updateHero();
    void updateScreenScroll(Vec2 heroPos);
    void savePositions();
    void step();
    int16_t between(uint16_t prev, uint16_t current);
public:
    Hero hero = {};

    Level();
    ~Level();
    Level(const Level&) = delete;
    Level& operator=(const Level&) = delete;

    void setBGLayer(Image *sprite, uint16_t spriteID, bool isHorizontalScroll);
    void setGameLayer(Image *sprite, uint8_t xCount, uint8_t yCount, uint16_t *ts, uint16_t emptyTileIndex);
    void addGameItem(GameItem &gi);

    // Call this once the hero and all items are in place
    void start();
    void update(uint16_t deltaTimeMS);
    // True once the hero was hit and has fallen off the level
    bool isHeroLost();
    void draw(Display *display);
    void keyPressed(uint8_t key);
    void keyReleased(uint8_t key);
    void keyDown(uint8_t key);
};

#endif
