#pragma once

#include "engine/game.h"

class MineScreen : public Game
{
private:
    static constexpr int BOARD_WIDTH = 20, BOARD_HEIGHT = 15;
    static constexpr uint8_t MINE = 9;
    enum CellState : uint8_t { CLOSE, OPEN, FLAG, DOUBT };

    // Number of mines around each cell, or MINE
    Grid<uint8_t, BOARD_WIDTH, BOARD_HEIGHT> board;
    Grid<CellState, BOARD_WIDTH, BOARD_HEIGHT> cells;
    int selectedX, selectedY;
    int totalMines;
    bool minesPlaced;

    void placeMines();
    void open(int x, int y);

    void onStart() override;
    void onDraw(Display *display) override;
    void onKey(uint8_t key) override;
    void onKeyHeld(uint8_t key) override;
public:
    using Game::Game;
};
