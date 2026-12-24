#pragma once

#include <utility>

#include "engine/game.h"

enum BLOCKTYPE {
    T_BLOCK = 1, 
    I_BLOCK = 2, 
    O_BLOCK = 3, 
    J_BLOCK = 4, 
    L_BLOCK = 5, 
    Z_BLOCK = 6, 
    S_BLOCK = 7
};

#define BLOCK_SIZE 4
#define totalBlockTypes 7

struct Block {
    bool cells[BLOCK_SIZE * BLOCK_SIZE] = {};
    uint8_t size = BLOCK_SIZE; // Turning moves the cells within a square of this size
    BLOCKTYPE type = T_BLOCK;

    Block() {}

    Block(BLOCKTYPE t) : type(t) {
        static constexpr struct { uint8_t size; const char *cells; } shapes[totalBlockTypes] = {
            {3, "###."
                ".#.."}, // T
            {4, "#..."
                "#..."
                "#..."
                "#..."}, // I
            {2, "##.."
                "##.."}, // O
            {3, ".#.."
                ".#.."
                "##.."}, // J
            {3, "#..."
                "#..."
                "##.."}, // L
            {3, "##.."
                ".##."}, // Z
            {3, ".##."
                "##.."}, // S
        };
        this->size = shapes[t - 1].size;
        const char *shape = shapes[t - 1].cells;
        for (int i = 0; shape[i] != 0; i++)
            this->cells[i] = shape[i] == '#';
    }

    void rotate() {
        //Transpose
        for (int r = 0; r < size; r++) {
            for (int c = r; c < size; c++) {
                std::swap(cells[r * BLOCK_SIZE + c], cells[c * BLOCK_SIZE + r]);
            }
        }

        //Reverse elements on row order
        for (int r = 0; r < size; r++) {
            for (int c = 0; c < size/2; c++) {
                std::swap(cells[r * BLOCK_SIZE + c], cells[r * BLOCK_SIZE + (size-c-1)]);
            }
        }
    }
};

class TetrisScreen : public Game
{
private:
    static constexpr int BOARD_WIDTH = 12, BOARD_HEIGHT = 20;

    // Type of the block in each cell, or 0
    Grid<uint8_t, BOARD_WIDTH, BOARD_HEIGHT> board;
    struct Block currentBlock, nextBlock;
    int currentBlockX, currentBlockY;

    const Color DARKBG = Color(181, 44, 49);
    const Color LIGHTBG = Color(210, 47, 48);
    const Color blockColors[8] = {
        Color(210, 47, 48),
        Color(133, 50, 239),
        Color(145, 195, 206),
        Color(234, 223, 48),

        Color(25, 135, 212),
        Color(243, 164, 141),
        Color(30, 130, 76),
        Color(173, 239, 89),
    };

    bool canPlace(Block block, int x, int y);
    void createNewBlock();
    void placeBlock();
    void removeFullRows();
    void removeRow(int row);
    void drawCell(Display *display, int x, int y, uint8_t type);

    void onStart() override;
    void onTick() override;
    void onDraw(Display *display) override;
    void onKey(uint8_t key) override;
    void onKeyHeld(uint8_t key) override;
public:
    using Game::Game;
};
