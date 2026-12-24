#include "screens/g2048screen.h"

#include <string>

void G2048Screen::onStart() {
    this->board.fill(0);
    this->addRandomBlock();
    this->addRandomBlock();
}

// The board must have an empty cell
void G2048Screen::addRandomBlock() {
    int skip = randomInt(this->board.count(0));
    for (int i = 0; i < BOARDSIZE*BOARDSIZE; i++) {
        int x = i % BOARDSIZE, y = i / BOARDSIZE;
        if(this->board.get(x, y) == 0 && skip-- == 0) {
            this->board.set(x, y, 1);
            return;
        }
    }
}

// Slides one row or column towards the cell x, y. The direction dx, dy leads
// away from that cell. Returns whether anything changed.
bool G2048Screen::slideLine(int x, int y, int dx, int dy) {
    uint8_t line[BOARDSIZE] = {};
    int count = 0;
    bool canMerge = false;
    for (int i = 0; i < BOARDSIZE; i++) {
        uint8_t value = this->board.get(x + i*dx, y + i*dy);
        if(value == 0)
            continue;
        if(canMerge && line[count-1] == value) {
            line[count-1]++;
            this->addScore(1 << line[count-1]);
            canMerge = false; // A block merges only once per move
        } else {
            line[count++] = value;
            canMerge = true;
        }
    }

    bool changed = false;
    for (int i = 0; i < BOARDSIZE; i++) {
        if(this->board.get(x + i*dx, y + i*dy) != line[i])
            changed = true;
        this->board.set(x + i*dx, y + i*dy, line[i]);
    }
    return changed;
}

bool G2048Screen::canMove() {
    for (int y = 0; y < BOARDSIZE; y++)
        for (int x = 0; x < BOARDSIZE; x++) {
            uint8_t value = this->board.get(x, y);
            if(value == 0 || value == this->board.get(x + 1, y) || value == this->board.get(x, y + 1))
                return true;
        }
    return false;
}

void G2048Screen::onKey(uint8_t key) {
    const int LAST = BOARDSIZE - 1;
    uint32_t oldScore = this->score();
    bool changed = false;
    for (int i = 0; i < BOARDSIZE; i++) {
        if(key == KEY_LEFT)
            changed |= this->slideLine(0, i, 1, 0);
        else if(key == KEY_RIGHT)
            changed |= this->slideLine(LAST, i, -1, 0);
        else if(key == KEY_UP)
            changed |= this->slideLine(i, 0, 0, 1);
        else if(key == KEY_DOWN)
            changed |= this->slideLine(i, LAST, 0, -1);
    }
    if(!changed)
        return;

    playSound(this->score() > oldScore ? SOUND_PICKUP : SOUND_MOVE);
    this->addRandomBlock();
    if(!this->canMove())
        this->gameOver();
}

void G2048Screen::onDraw(Display *display) {
    display->clear(Color(156, 140, 125));
    for (int y = 0; y < BOARDSIZE; y++) {
        for (int x = 0; x < BOARDSIZE; x++) {
            uint8_t value = this->board.get(x, y);
            Color color = value < 12 ? this->colors[value] : Color(32, 32, 32);
            display->fillRect(Rect2(5 + 80*x, 5 + 60*y, 70, 50), color);
            if(value != 0) {
                std::string text = std::to_string(1 << value);
                bool isLong = text.length() > 5;
                drawText(display, text, 40 + 80*x, (isLong ? 26 : 22) + 60*y, Align::CENTER, isLong ? 1 : 2);
            }
        }
    }
}
