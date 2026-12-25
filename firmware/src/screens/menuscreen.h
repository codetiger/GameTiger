#pragma once

#include "engine/screen.h"

// The first screen: a row of large icons that slides, with the entries for the home screen in registry.cpp
class MenuScreen : public Screen
{
private:
    uint8_t selected;
    int position; // Of the row, in 1/256 icons. Moves towards the selected one.
    bool showsMissing = false; // Tells that the selected entry does not work yet

public:
    MenuScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint8_t selected);

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
};
