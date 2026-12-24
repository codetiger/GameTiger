#include "screens/snakescreen.h"

#include <string>

void SnakeScreen::onStart() {
    this->snakeDir = this->nextDir = KEY_RIGHT;
    this->snakeLength = START_LENGTH;
    for (int i = 0; i < START_LENGTH; i++)
        this->snakeBlocks[i] = Vec2(15 - i, 12);
    this->createNewFood();
    this->setSpeed(1);
    this->waitForStart();
}

void SnakeScreen::setSpeed(uint8_t speed) {
    this->gameSpeed = speed;
    this->setTickTime(350 - speed * 25);
}

bool SnakeScreen::isOnSnake(Vec2 pos, int length) {
    for (int i = 0; i < length; i++)
        if(this->snakeBlocks[i] == pos)
            return true;
    return false;
}

void SnakeScreen::createNewFood() {
    do {
        this->foodPos = Vec2(randomInt(BOARD_WIDTH), randomInt(BOARD_HEIGHT));
    } while(this->isOnSnake(this->foodPos, this->snakeLength));
}

void SnakeScreen::onTick() {
    this->snakeDir = this->nextDir;
    Vec2 head = this->snakeBlocks[0];
    if(this->snakeDir == KEY_UP) head.y--;
    else if(this->snakeDir == KEY_DOWN) head.y++;
    else if(this->snakeDir == KEY_LEFT) head.x--;
    else head.x++;

    // The end of the tail moves away, unless the snake grows
    bool grows = head == this->foodPos;
    int length = grows ? this->snakeLength : this->snakeLength - 1;
    if(head.x < 0 || head.x >= BOARD_WIDTH || head.y < 0 || head.y >= BOARD_HEIGHT || this->isOnSnake(head, length)) {
        this->gameOver();
        return;
    }

    if(grows)
        this->snakeLength++;
    for (int i = this->snakeLength - 1; i > 0; i--)
        this->snakeBlocks[i] = this->snakeBlocks[i-1];
    this->snakeBlocks[0] = head;

    if(grows) {
        this->addScore(1);
        playSound(SOUND_PICKUP);
        if(this->snakeLength == BOARD_WIDTH * BOARD_HEIGHT)
            this->gameWon();
        else
            this->createNewFood();
    }
}

void SnakeScreen::drawBlock(Display *display, Vec2 pos) {
    int x = 10 + pos.x * 10, y = 30 + pos.y * 10;
    display->rect(Rect2(x, y, 11, 11), this->dark);
    display->fillRect(Rect2(x+2, y+2, 7, 7), this->dark);
}

void SnakeScreen::onDraw(Display *display) {
    display->clear(this->light);
    display->rect(Rect2(10, 30, BOARD_WIDTH*10 + 1, BOARD_HEIGHT*10 + 1), this->dark);
    for (int i = 0; i < this->snakeLength; i++)
        this->drawBlock(display, this->snakeBlocks[i]);
    this->drawBlock(display, this->foodPos);

    drawText(display, "Best " + std::to_string(this->highScore()), 12, 8);
    drawText(display, "Score " + std::to_string(this->score()), 200, 8);
}

void SnakeScreen::onKey(uint8_t key) {
    // The snake cannot turn back into itself
    if((key == KEY_DOWN && this->snakeDir != KEY_UP) ||
        (key == KEY_UP && this->snakeDir != KEY_DOWN) ||
        (key == KEY_LEFT && this->snakeDir != KEY_RIGHT) ||
        (key == KEY_RIGHT && this->snakeDir != KEY_LEFT))
        this->nextDir = key;
    else if(key == KEY_A && this->gameSpeed < 12)
        this->setSpeed(this->gameSpeed + 1);
    else if(key == KEY_B)
        this->pause();
}
