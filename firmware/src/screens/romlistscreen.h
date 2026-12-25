#pragma once

#include "engine/romstore.h"
#include "engine/screen.h"
#include "engine/tilemap.h"
#include "screens/cardgame.h"

// Lists the games of one kind on the microSD card, and runs the chosen one
class RomListScreen : public Screen
{
private:
    const CardGameKind &kind;
    enum {LIST, COPYING, MESSAGE, PLAYING} state = LIST;
    TileMap *bgLayer = NULL;
    // Freed while a game runs, as it needs the memory
    RomEntry *entries = NULL;
    int count = 0, selected = 0;
    uint16_t repeatCount = 0;
    const char *message = NULL;
    bool cardProblem = false; // The message is about the card, not about one game
    char title[sizeof(RomEntry::title)]; // Of the chosen game
    RomCopy *copy = NULL;
    CardGame *game = NULL;

    void openList();
    void closeList();
    void showMessage(const char *text, bool cardProblem);
    void move(int distance);
    void startCopy();
    void handleCopy(RomCopy::Status status);
    void play(const char *savePath);
    void drawList(Display *display);

public:
    RomListScreen(const CardGameKind &kind, ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~RomListScreen();

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
    void keyReleased(uint8_t key);
    void keyDown(uint8_t key);
};
