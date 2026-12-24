#pragma once

#include <string.h>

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

struct Block{
    bool cells[16];
    uint8_t size;
    BLOCKTYPE type;
    
    Block() {
        size = 4;
        bool ca[16] = {
            0, 0, 0, 0,
            0, 0, 0, 0,
            0, 0, 0, 0,
            0, 0, 0, 0
        };
        memcpy(cells, ca, sizeof(ca));
    }

    Block(BLOCKTYPE t) {
        type = t; 
        if(type == T_BLOCK) {
            size = 3;
            bool ca[16] = {
                1, 1, 1, 0,
                0, 1, 0, 0,
                0, 0, 0, 0,
                0, 0, 0, 0
            };
            memcpy(cells, ca, sizeof(ca));
        } else if(type == I_BLOCK) {
            size = 4;
            bool ca[16] = {
                1, 0, 0, 0,
                1, 0, 0, 0,
                1, 0, 0, 0,
                1, 0, 0, 0
            };
            memcpy(cells, ca, sizeof(ca));
        } else if(type == O_BLOCK) {
            size = 2;
            bool ca[16] = {
                1, 1, 0, 0,
                1, 1, 0, 0,
                0, 0, 0, 0,
                0, 0, 0, 0
            };
            memcpy(cells, ca, sizeof(ca));
        } else if(type == J_BLOCK) {
            size = 3;
            bool ca[16] = {
                0, 1, 0, 0,
                0, 1, 0, 0,
                1, 1, 0, 0,
                0, 0, 0, 0
            };
            memcpy(cells, ca, sizeof(ca));
        } else if(type == L_BLOCK) {
            size = 3;
            bool ca[16] = {
                1, 0, 0, 0,
                1, 0, 0, 0,
                1, 1, 0, 0,
                0, 0, 0, 0
            };
            memcpy(cells, ca, sizeof(ca));
        } else if(type == Z_BLOCK) {
            size = 3;
            bool ca[16] = {
                1, 1, 0, 0,
                0, 1, 1, 0,
                0, 0, 0, 0,
                0, 0, 0, 0
            };
            memcpy(cells, ca, sizeof(ca));
        } else if(type == S_BLOCK) {
            size = 3;
            bool ca[16] = {
                0, 1, 1, 0,
                1, 1, 0, 0,
                0, 0, 0, 0,
                0, 0, 0, 0
            };
            memcpy(cells, ca, sizeof(ca));
        }
    }
    
    void rotate() {
        //Transpose
        for (int r = 0; r < size; r++) {
            for (int c = r; c < size; c++) {
                int temp = cells[r * BLOCK_SIZE + c];
                cells[r * BLOCK_SIZE + c] = cells[c * BLOCK_SIZE + r];
                cells[c * BLOCK_SIZE + r] = temp;
            }
        }

        //Reverse elements on row order
        for (int r = 0; r < size; r++) {
            for (int c = 0; c < size/2; c++) {
                int temp = cells[r * BLOCK_SIZE + c];
                cells[r * BLOCK_SIZE + c] = cells[r * BLOCK_SIZE + (size-c-1)];
                cells[r * BLOCK_SIZE + (size-c-1)] = temp;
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
        Color(169, 238, 88),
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
