#include "screens/ticscreen.h"

#include <algorithm>

#include "generated/allGameSprite.h"

void TicScreen::onStart() {
    this->turn = randomInt(2) == 0 ? O_TIC : X_TIC;
    this->moveCount = 0;
    this->sx = this->sy = 0;
    // Number of moves the computer looks ahead
    this->maxDepth = this->option == 3 ? 9 : this->option == 2 ? 5 : 2;
    shuffle(this->pInd);
    this->board.value = 0;
}

void TicScreen::play(uint8_t index, TICTYPE type) {
    this->board.setCellValue(index, type);
    this->moveCount++;
    playSound(type == O_TIC ? SOUND_MOVE : SOUND_DROP);
    this->turn = type == O_TIC ? X_TIC : O_TIC;

    TICTYPE winner = this->board.getWinner();
    if(winner == O_TIC)
        this->gameWon();
    else if(winner == X_TIC)
        this->gameOver("Computer won");
    else if(this->board.isFull())
        this->gameOver("Game draw");
}

void TicScreen::onUpdate(uint16_t deltaTimeMS) {
    if(this->turn == X_TIC)
        this->play(this->bestMove(), X_TIC);
}

void TicScreen::onDraw(Display *display) {
    display->clear(Color(100, 71, 195));
    for (uint8_t y = 0; y < TIC_BOARDSIZE; y++)
        for (uint8_t x = 0; x < TIC_BOARDSIZE; x++)
            allGameSprite.drawSprite(display, tttBlockFrames[this->board.getCellValue(x, y)], Vec2(x, y) * 60 + 30);

    drawTextCentered(display, "Tic Tac Toe", 2, 2);
    if(!this->isPlaying())
        return;

    if(this->turn == O_TIC)
        display->rect(Rect2(30+this->sx*60, 30+this->sy*60, 60, 60), GREENCOLOR);
    drawText(display, "Turn", 236, 130, Align::LEFT, 2);
    drawText(display, this->turn == O_TIC ? "You" : "Comp", 238, 160, Align::LEFT, 2);
}

int16_t TicScreen::minimax(uint8_t origDepth, uint8_t curDepth, bool isAI) {
    int16_t score = 0, bestScore = isAI ? -999 : 999;
    if (board.getWinner() != E_TIC)
        return isAI ? -1 : 1;
    else if(curDepth < 9 && curDepth - origDepth < this->maxDepth) {
        for(int i = 0; i < TIC_BOARDSIZE*TIC_BOARDSIZE; i++) {
            if (board.getCellValue(pInd[i]) == E_TIC) {
                board.setCellValue(pInd[i], isAI ? X_TIC : O_TIC);
                score = minimax(origDepth, curDepth + 1, !isAI);
                board.setCellValue(pInd[i], E_TIC);
                if((isAI && score > bestScore) || (!isAI && score < bestScore))
                    bestScore = score;
            }
        }
        return bestScore;
    } else
        return 0;
}

uint8_t TicScreen::bestMove() {
    uint8_t index = 0;
    int16_t score = 0, bestScore = -999;
    for(int i = 0; i < TIC_BOARDSIZE*TIC_BOARDSIZE; i++) {
        if (board.getCellValue(pInd[i]) == E_TIC) {
            board.setCellValue(pInd[i], X_TIC);
            score = minimax(this->moveCount, this->moveCount + 1, false);
            board.setCellValue(pInd[i], E_TIC);
            if(score > bestScore) {
                bestScore = score;
                index = pInd[i];
            }
        }
    }
    return index;
}

void TicScreen::onKey(uint8_t key) {
    if(key == KEY_UP)
        this->sy = std::max(this->sy - 1, 0);
    else if(key == KEY_DOWN)
        this->sy = std::min(this->sy + 1, TIC_BOARDSIZE - 1);
    else if(key == KEY_LEFT)
        this->sx = std::max(this->sx - 1, 0);
    else if(key == KEY_RIGHT)
        this->sx = std::min(this->sx + 1, TIC_BOARDSIZE - 1);
    else if(key == KEY_A && this->turn == O_TIC && this->board.getCellValue(this->sx, this->sy) == E_TIC)
        this->play(this->sy * TIC_BOARDSIZE + this->sx, O_TIC);
}
