#include "screens/ticscreen.h"

#include <algorithm>

#include "generated/allGameSprite.h"

void TicScreen::onStart() {
    this->turn = randomInt(2) == 0 ? O_TIC : X_TIC;
    this->sx = this->sy = 0;
    // Number of moves the computer looks ahead
    this->maxDepth = this->option == 3 ? 9 : this->option == 2 ? 5 : 2;
    shuffle(this->pInd);
    this->board = TicBoard();
}

void TicScreen::play(uint8_t index, TICTYPE type) {
    this->board.cells[index] = type;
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
            allGameSprite.drawSprite(display, tttBlockFrames[this->board.cells[y * TIC_BOARDSIZE + x]], Vec2(x, y) * 60 + 30);

    drawTextCentered(display, "Tic Tac Toe", 2, 2);
    if(!this->isPlaying())
        return;

    if(this->turn == O_TIC)
        display->rect(Rect2(30+this->sx*60, 30+this->sy*60, 60, 60), GREENCOLOR);
    drawText(display, "Turn", 236, 130, Align::LEFT, 2);
    drawText(display, this->turn == O_TIC ? "You" : "Comp", 238, 160, Align::LEFT, 2);
}

int TicScreen::minimax(uint8_t depth, bool isAI, int worst, int best) {
    if(this->board.getWinner() != E_TIC)
        return isAI ? -1 : 1;
    if(depth == this->maxDepth || this->board.isFull())
        return 0;

    for (uint8_t index : this->pInd) {
        TICTYPE &cell = this->board.cells[index];
        if(cell != E_TIC)
            continue;
        cell = isAI ? X_TIC : O_TIC;
        int score = this->minimax(depth + 1, !isAI, worst, best);
        cell = E_TIC;
        if(isAI)
            worst = std::max(worst, score);
        else
            best = std::min(best, score);
        // The other side has a better choice earlier on, so the rest does not matter
        if(worst >= best)
            break;
    }
    return isAI ? worst : best;
}

uint8_t TicScreen::bestMove() {
    uint8_t bestIndex = 0;
    int bestScore = -2;
    for (uint8_t index : this->pInd) {
        TICTYPE &cell = this->board.cells[index];
        if(cell != E_TIC)
            continue;
        cell = X_TIC;
        int score = this->minimax(1, false, bestScore, 2);
        cell = E_TIC;
        if(score > bestScore) {
            bestScore = score;
            bestIndex = index;
        }
    }
    return bestIndex;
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
    else if(key == KEY_A && this->turn == O_TIC && this->board.cells[this->sy * TIC_BOARDSIZE + this->sx] == E_TIC)
        this->play(this->sy * TIC_BOARDSIZE + this->sx, O_TIC);
}
