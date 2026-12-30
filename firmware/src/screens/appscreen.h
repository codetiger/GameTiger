#ifndef _GAME_TIGER_APPSCREEN_H
#define _GAME_TIGER_APPSCREEN_H

#include "engine/applink.h"
#include "engine/screen.h"

// The option that starts the program at once, to go on with its last game
#define APP_OPTION_CONTINUE 2

// Shows the keys of the separate program in the slot, which the home screen has just
// copied there, and starts it. A program without keys starts at once.
class AppScreen : public Screen {
private:
    const AppHeader *header;
    bool isIntact;
    char title[APP_NAME_SIZE];

public:
    AppScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option);

    void update(uint16_t deltaTimeMS) override;
    void draw(Display *display) override;
    void keyPressed(uint8_t key) override;
};

#endif
