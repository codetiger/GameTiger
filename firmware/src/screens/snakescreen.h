#pragma once

#include "engine/game.h"

class SnakeScreen : public Game
{
private:
    static constexpr int BOARD_WIDTH = 30, BOARD_HEIGHT = 20;
    static constexpr int START_LENGTH = 3;

    Color dark = Color(31, 31, 31), light = Color(157, 195, 140);

    // Direction of the last step, and the one to take next
    uint8_t snakeDir, nextDir;
    uint8_t gameSpeed;
    Vec2 foodPos;
    uint16_t snakeLength;
    Vec2 snakeBlocks[BOARD_WIDTH * BOARD_HEIGHT]; // Starts with the head

    void setSpeed(uint8_t speed);
    void createNewFood();
    bool isOnSnake(Vec2 pos, int length);
    void drawBlock(Display *display, Vec2 pos);

    void onStart() override;
    void onTick() override;
    void onDraw(Display *display) override;
    void onKey(uint8_t key) override;
public:
    using Game::Game;
};
