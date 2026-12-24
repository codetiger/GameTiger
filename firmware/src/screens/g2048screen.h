#pragma once

#include "engine/game.h"

class G2048Screen : public Game
{
private:
    static constexpr int BOARDSIZE = 4;

    // 0 is an empty cell, and n is the number 2^n
    Grid<uint8_t, BOARDSIZE, BOARDSIZE> board;

    const Color colors[12] = {
        Color(180, 165, 147),
        Color(233, 221, 209),
        Color(233, 217, 187),
        Color(237, 162, 102),

        Color(241, 129, 80),
        Color(241, 101, 78),
        Color(240, 70, 45),
        Color(232, 198, 96),

        Color(231, 195, 80),
        Color(232, 190, 64),
        Color(231, 186, 49),
        Color(231, 182, 36),
    };

    void addRandomBlock();
    bool slideLine(int x, int y, int dx, int dy);
    bool canMove();

    void onStart() override;
    void onDraw(Display *display) override;
    void onKey(uint8_t key) override;
public:
    using Game::Game;
};
