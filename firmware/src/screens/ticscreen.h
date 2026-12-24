#pragma once

#include "engine/game.h"

#define TIC_BOARDSIZE 3
enum TICTYPE : uint8_t {
    E_TIC = 0, 
    O_TIC = 1, 
    X_TIC = 2, 
};

struct TicBoard {
    TICTYPE cells[TIC_BOARDSIZE * TIC_BOARDSIZE] = {};

    TICTYPE getWinner() const {
        static constexpr uint8_t wins[8][3] = {{0,1,2}, {3,4,5}, {6,7,8}, {0,3,6}, {1,4,7}, {2,5,8}, {0,4,8}, {2,4,6}};
        for (auto &win : wins) {
            TICTYPE first = this->cells[win[0]];
            if(first != E_TIC && first == this->cells[win[1]] && first == this->cells[win[2]])
                return first;
        }
        return E_TIC;
    }

    bool isFull() const {
        for (TICTYPE cell : this->cells)
            if(cell == E_TIC)
                return false;
        return true;
    }
};

class TicScreen : public Game
{
private:
    TicBoard board;
    TICTYPE turn;
    uint8_t sx, sy, maxDepth;
    // Order in which the computer looks at the cells
    uint8_t pInd[9] = {0, 1, 2, 3, 4, 5, 6, 7, 8};

    void play(uint8_t index, TICTYPE type);
    uint8_t bestMove();
    // Result of the best play for both sides: 1 if the computer wins, -1 if the
    // player wins, or else 0. Results outside of worst to best need not be exact.
    int minimax(uint8_t depth, bool isAI, int worst, int best);

    void onStart() override;
    void onUpdate(uint16_t deltaTimeMS) override;
    void onDraw(Display *display) override;
    void onKey(uint8_t key) override;
public:
    using Game::Game;
};
