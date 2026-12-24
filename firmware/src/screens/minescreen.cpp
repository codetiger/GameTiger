#include "screens/minescreen.h"

#include <stdlib.h>
#include <algorithm>
#include <vector>

#include "generated/allGameSprite.h"

void MineScreen::onStart() {
    this->selectedX = 0;
    this->selectedY = 0;
    this->totalMines = 15 * this->option;
    this->minesPlaced = false;
    this->board.fill(0);
    this->cells.fill(CLOSE);
    // Holding an arrow key moves the selection quickly
    this->setKeyRepeat(250, 72);
}

// Leaves out the selected cell and the ones around it, so that the first cell a
// player opens is always safe
void MineScreen::placeMines() {
    this->minesPlaced = true;
    for (int placed = 0; placed < this->totalMines;) {
        int x = randomInt(BOARD_WIDTH), y = randomInt(BOARD_HEIGHT);
        if(this->board.get(x, y) == MINE || (abs(x - this->selectedX) <= 1 && abs(y - this->selectedY) <= 1))
            continue;
        this->board.set(x, y, MINE);
        placed++;
        for (int ny = y - 1; ny <= y + 1; ny++)
            for (int nx = x - 1; nx <= x + 1; nx++)
                if(this->board.get(nx, ny) != MINE)
                    this->board.set(nx, ny, this->board.get(nx, ny) + 1);
    }
}

// Opens a cell. If no mine is near, the cells around it are opened as well, and
// so on. This uses a list, as the stack is too small for a recursive function.
void MineScreen::open(int x, int y) {
    std::vector<Vec2> empty;
    this->cells.set(x, y, OPEN);
    if(this->board.get(x, y) == 0)
        empty.push_back(Vec2(x, y));

    while(!empty.empty()) {
        Vec2 pos = empty.back();
        empty.pop_back();
        for (int ny = pos.y - 1; ny <= pos.y + 1; ny++)
            for (int nx = pos.x - 1; nx <= pos.x + 1; nx++) {
                if(this->cells.get(nx, ny, OPEN) != CLOSE)
                    continue;
                this->cells.set(nx, ny, OPEN);
                if(this->board.get(nx, ny) == 0)
                    empty.push_back(Vec2(nx, ny));
            }
    }
}

void MineScreen::onDraw(Display *display) {
    for (int y = 0; y < BOARD_HEIGHT; y++) {
        for (int x = 0; x < BOARD_WIDTH; x++) {
            uint16_t sprite;
            CellState cell = this->cells.get(x, y);
            uint8_t value = this->board.get(x, y);
            if(cell == CLOSE)
                sprite = sweeperFrames[9];
            else if(cell == FLAG)
                sprite = sweeperFrames[11];
            else if(cell == DOUBT)
                sprite = sweeperFrames[13];
            else
                sprite = value == MINE ? sweeperFrames[10] : sweeperFrames[0] + value;
            allGameSprite.drawSprite(display, sprite, Vec2(x, y)*16);
        }
    }

    if(this->isPlaying())
        display->rect(Rect2(this->selectedX*16, this->selectedY*16, 16, 16), REDCOLOR);
}

void MineScreen::onKey(uint8_t key) {
    int x = this->selectedX, y = this->selectedY;
    CellState cell = this->cells.get(x, y);

    if(key == KEY_UP)
        this->selectedY = std::max(y - 1, 0);
    else if(key == KEY_DOWN)
        this->selectedY = std::min(y + 1, BOARD_HEIGHT - 1);
    else if(key == KEY_LEFT)
        this->selectedX = std::max(x - 1, 0);
    else if(key == KEY_RIGHT)
        this->selectedX = std::min(x + 1, BOARD_WIDTH - 1);
    else if(key == KEY_A && (cell == CLOSE || cell == DOUBT)) {
        if(!this->minesPlaced)
            this->placeMines();
        this->open(x, y);
        playSound(SOUND_MOVE);
        if(this->board.get(x, y) == MINE) {
            this->cells.fill(OPEN);
            this->gameOver("Game Over", SOUND_EXPLOSION);
        } else if(this->cells.count(OPEN) == BOARD_WIDTH * BOARD_HEIGHT - this->totalMines)
            this->gameWon();
    } else if(key == KEY_B) {
        if(cell != OPEN)
            playSound(SOUND_CLICK);
        if(cell == CLOSE)
            this->cells.set(x, y, FLAG);
        else if(cell == FLAG)
            this->cells.set(x, y, DOUBT);
        else if(cell == DOUBT)
            this->cells.set(x, y, CLOSE);
    }
}

void MineScreen::onKeyHeld(uint8_t key) {
    if(key != KEY_A && key != KEY_B)
        this->onKey(key);
}
