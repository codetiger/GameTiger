#include "screens/tetrisscreen.h"

#include <string>

// Korobeiniki, a Russian folk song
static const char *MELODY = "Korobeiniki:d=8,o=4,b=140:"
    "4e5,b,c5,4d5,c5,b,4a,a,c5,4e5,d5,c5,4b.,c5,4d5,4e5,4c5,4a,2a,"
    "p,4d5,f5,4a5,g5,f5,4e5.,c5,4e5,d5,c5,4b,b,c5,4d5,4e5,4c5,4a,2a";
static const char *BASS = "Korobeiniki:d=8,o=3,b=140:"
    "e,e4,e,e4,e,e4,e,e4,a,a4,a,a4,a,a4,a,a4,g#,g#4,g#,g#4,e,e4,e,e4,a,a4,a,a4,a,a4,a,a4,"
    "d,d4,d,d4,d,d4,d,d4,c,c4,c,c4,c,c4,c,c4,b2,b,b2,b,e,e4,e,e4,a,a4,a,a4,a,a4,a,a4";

void TetrisScreen::onStart() {
    this->board.fill(0);
    // The first call only fills the next block
    this->createNewBlock();
    this->createNewBlock();
    this->setTickTime(750 - this->option * 100);
    this->setMusic(MELODY, BASS);
    this->waitForStart();
}

void TetrisScreen::createNewBlock() {
    this->currentBlock = this->nextBlock;
    this->nextBlock = Block(static_cast<BLOCKTYPE>(1 + randomInt(totalBlockTypes)));
    this->currentBlockX = BOARD_WIDTH / 2 - 2;
    this->currentBlockY = 0;
}

bool TetrisScreen::canPlace(Block block, int x, int y) {
    for (int r = 0; r < block.size; r++)
        for (int c = 0; c < block.size; c++)
            // Cells outside of the board count as filled
            if(block.cells[r * BLOCK_SIZE + c] && this->board.get(x + c, y + r, 1) != 0)
                return false;
    return true;
}

void TetrisScreen::onTick() {
    if(this->canPlace(this->currentBlock, this->currentBlockX, this->currentBlockY + 1))
        this->currentBlockY++;
    else
        this->placeBlock();
}

// Leaves the current block where it is, and starts with the next one
void TetrisScreen::placeBlock() {
    for (int r = 0; r < this->currentBlock.size; r++)
        for (int c = 0; c < this->currentBlock.size; c++)
            if(this->currentBlock.cells[r * BLOCK_SIZE + c])
                this->board.set(this->currentBlockX + c, this->currentBlockY + r, this->currentBlock.type);

    this->removeFullRows();
    this->createNewBlock();
    if(!this->canPlace(this->currentBlock, this->currentBlockX, this->currentBlockY))
        this->gameOver();
}

void TetrisScreen::removeFullRows() {
    int removed = 0;
    for (int y = 0; y < BOARD_HEIGHT; y++) {
        bool isFull = true;
        for (int x = 0; x < BOARD_WIDTH; x++)
            isFull = isFull && this->board.get(x, y) != 0;
        if(isFull) {
            this->removeRow(y);
            removed++;
        }
    }
    this->addScore(removed * removed);
    playSound(removed > 0 ? SOUND_BONUS : SOUND_DROP);
}

void TetrisScreen::removeRow(int row) {
    // Above the top row, get returns empty cells
    for (int y = row; y >= 0; y--)
        for (int x = 0; x < BOARD_WIDTH; x++)
            this->board.set(x, y, this->board.get(x, y - 1));
}

void TetrisScreen::drawCell(Display *display, int x, int y, uint8_t type) {
    display->fillRect(Rect2(x, y, 11, 11), this->blockColors[type]);
    display->rect(Rect2(x, y, 12, 12), WHITECOLOR);
}

void TetrisScreen::onDraw(Display *display) {
    display->clear(Color(247, 72, 69));
    display->fillRect(Rect2(45, 0, 5, 240), DARKBG);
    display->fillRect(Rect2(194, 0, 5, 240), DARKBG);
    display->fillRect(Rect2(50, 0, 144, 240), LIGHTBG);
    display->fillRect(Rect2(215, 25, 80, 80), DARKBG);
    display->fillRect(Rect2(220, 30, 70, 70), LIGHTBG);

    for (int y = 0; y < BOARD_HEIGHT; y++)
        for (int x = 0; x < BOARD_WIDTH; x++)
            if(this->board.get(x, y) != 0)
                this->drawCell(display, 50 + 12*x, 12*y, this->board.get(x, y));

    for (int r = 0; r < BLOCK_SIZE; r++)
        for (int c = 0; c < BLOCK_SIZE; c++) {
            if(this->currentBlock.cells[r * BLOCK_SIZE + c])
                this->drawCell(display, 50 + 12*(this->currentBlockX + c), 12*(this->currentBlockY + r), this->currentBlock.type);
            if(this->nextBlock.cells[r * BLOCK_SIZE + c])
                this->drawCell(display, 235 + 12*c, 45 + 12*r, this->nextBlock.type);
        }

    drawText(display, "Score", 255, 124, Align::CENTER);
    drawText(display, std::to_string(this->score()), 255, 142, Align::CENTER, 2);
    drawText(display, "Best", 255, 180, Align::CENTER);
    drawText(display, std::to_string(this->highScore()), 255, 198, Align::CENTER, 2);
}

void TetrisScreen::onKey(uint8_t key) {
    if(key == KEY_B)
        this->pause();
    else if(key == KEY_LEFT && this->canPlace(this->currentBlock, this->currentBlockX - 1, this->currentBlockY))
        this->currentBlockX--;
    else if(key == KEY_RIGHT && this->canPlace(this->currentBlock, this->currentBlockX + 1, this->currentBlockY))
        this->currentBlockX++;
    else if(key == KEY_DOWN && this->canPlace(this->currentBlock, this->currentBlockX, this->currentBlockY + 1))
        this->currentBlockY++;
    else if(key == KEY_A) {
        Block rotated = this->currentBlock;
        rotated.rotate();
        if(this->canPlace(rotated, this->currentBlockX, this->currentBlockY)) {
            this->currentBlock = rotated;
            playSound(SOUND_MOVE);
        }
    }
}

void TetrisScreen::onKeyHeld(uint8_t key) {
    if(key == KEY_DOWN)
        this->onKey(key);
}
