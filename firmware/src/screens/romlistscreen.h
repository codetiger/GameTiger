#pragma once

#include "engine/romstore.h"
#include "engine/screen.h"
#include "screens/cardgame.h"

// Lists the games of one kind on the microSD card, and runs the chosen one. The list
// can also have built-in games, which are screens of their own.
class RomListScreen : public Screen
{
private:
    const CardGameKind &kind;
    enum {LIST, COPYING, MESSAGE, PLAYING} state = LIST;
    // Freed while a game runs, as it needs the memory
    RomEntry *entries = NULL;
    int count = 0, selected = 0;
    uint8_t level = 1, levelCount = 0; // Of the selected game
    // Their names if the game is on the card. That is only read once the selection
    // stays for a moment, as it takes too long while the list moves.
    char levelNames[96];
    bool hasLevels = false; // Whether the two above are known
    uint16_t selectedTime = 0;
    const char *cardNote = NULL; // Why there are only built-in games
    uint16_t repeatCount = 0;
    const char *message = NULL;
    bool cardProblem = false; // The message is about the card, not about one game
    char title[sizeof(RomEntry::title)]; // Of the chosen game
    RomCopy *copy = NULL;
    uint32_t fileId = 0; // Of the chosen file, for the program that opens it
    CardGame *game = NULL;

    // Whether there is only one file, which starts without a list
    bool isSingle() const { return this->kind.format->fileName != NULL; }
    static bool isBuiltIn(const RomEntry &entry);
    static uint32_t getTitleId(const RomEntry &entry);
    void openList();
    void closeList();
    void showMessage(const char *text, bool cardProblem);
    void select(int index);
    bool selectLast();
    void move(int distance);
    void findLevels();
    const char *getLevelName();
    void changeLevel(int change);
    void start();
    void startCopy();
    void handleCopy(RomCopy::Status status);
    void play(const char *savePath);
    void playFile(const RomEntry &entry);
    void copyProgram(const RomEntry &entry);
    void showProblem(RomCopy::Status status);
    void drawList(Display *display);
    void drawDetails(Display *display);

public:
    RomListScreen(const CardGameKind &kind, ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint32_t highscore, uint8_t option);
    ~RomListScreen();

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
    void keyReleased(uint8_t key);
    void keyDown(uint8_t key);
    bool isFullScreen() const { return this->state == PLAYING && this->game->isFullScreen(); }
};
