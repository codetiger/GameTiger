#ifndef _GAME_TIGER_APPSCREEN_H
#define _GAME_TIGER_APPSCREEN_H

#include "engine/applink.h"
#include "screens/cardgame.h"

// Shows the keys of a separate program such as Doom, and starts it
class AppScreen : public CardGame {
private:
    const char *title;
    const AppHeader *header;
    bool isIntact;
    uint32_t fileId;

public:
    // The program receives the id of a file that it should open, see engine/applink.h
    AppScreen(ScreenEnum id, const char *title, ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *program, uint32_t size, uint32_t fileId = 0);

    bool finishSave() override { return true; } // It has its own saves
    void update(uint16_t deltaTimeMS) override {}
    void draw(Display *display) override;
    void keyPressed(uint8_t key) override;
};

#endif
