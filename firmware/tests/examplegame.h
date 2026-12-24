#pragma once

#include <string>

#include "engine/game.h"

// A small but complete game: catch the falling ball with the bar. Copy it as a
// starting point, see docs/game_api.md.
class ExampleGame : public Game
{
private:
    static constexpr int BAR_WIDTH = 48, BAR_Y = 220, BALL_SIZE = 8;

    int barX;
    int ballX, ballY;

    void dropBall() {
        this->ballX = randomInt(DISPLAY_WIDTH - BALL_SIZE);
        this->ballY = 24;
    }

    void onStart() override {
        this->barX = (DISPLAY_WIDTH - BAR_WIDTH) / 2;
        this->dropBall();
        this->setTickTime(20);
        this->waitForStart();
    }

    void onTick() override {
        if(this->isHeld(KEY_LEFT))
            this->barX = std::max(this->barX - 5, 0);
        if(this->isHeld(KEY_RIGHT))
            this->barX = std::min(this->barX + 5, DISPLAY_WIDTH - BAR_WIDTH);

        this->ballY += 2 + this->score() / 5;
        if(this->ballY + BALL_SIZE < BAR_Y)
            return;
        if(this->ballX + BALL_SIZE > this->barX && this->ballX < this->barX + BAR_WIDTH) {
            this->addScore(1);
            playSound(SOUND_PICKUP);
            this->dropBall();
        } else
            this->gameOver();
    }

    void onDraw(Display *display) override {
        display->clear(Color(20, 40, 80));
        display->fillRect(Rect2(this->barX, BAR_Y, BAR_WIDTH, 6), WHITECOLOR);
        display->fillRect(Rect2(this->ballX, this->ballY, BALL_SIZE, BALL_SIZE), Color(255, 200, 0));
        drawTextCentered(display, "Score " + std::to_string(this->score()), 6);
    }
public:
    using Game::Game;
};
