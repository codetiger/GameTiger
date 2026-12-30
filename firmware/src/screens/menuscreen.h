#pragma once

#include "engine/romstore.h"
#include "engine/screen.h"
#include "screens/appscreen.h"
#include "screens/menuapps.h"
#include "screens/registry.h"

#define MAX_MENU_APPS 16

// The first screen: a row of large icons that slides. It has the entries for the home
// screen in registry.cpp, with the programs on the card in place of the one for APPSCREEN.
class MenuScreen : public Screen
{
private:
    struct Item {
        int8_t screen; // Position in the registry
        int8_t app; // In apps, or -1
    };
    Item items[MAX_HOME_SCREENS + MAX_MENU_APPS];
    uint8_t itemCount = 0;
    MenuApp *apps = NULL;
    int appCount = 0;
    uint8_t *largeIcon = NULL; // Of the app with this number
    int largeApp = -1;
    RomCopy *copy = NULL; // Of the app that is about to start
    uint8_t appOption = 1; // For its AppScreen

    uint8_t selected = 0;
    int position; // Of the row, in 1/256 icons. Moves towards the selected one.
    bool showsMissing = false; // Tells that the selected entry does not work yet
    RomCopy::Status problem = RomCopy::READY; // Of the selected app, in a dialog

    void addItems();
    void select(int index);
    int findLastApp() const;
    bool hasLastApp() const;
    void startApp(int index, bool isContinued);
    void handleCopy(RomCopy::Status status);
    int getOffset(int from, int to) const;
    void drawIcon(Display *display, const Item &item, int x, int size, int alpha);
    void drawProblem(Display *display);

public:
    // Selects the entry at this position in the registry, or the program that was played
    // last for the one of APPSCREEN
    MenuScreen(ReturnCallback returnCallBack, HighScoreCallback highScoreCallBack, uint8_t selected);
    ~MenuScreen();

    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void keyPressed(uint8_t key);
};
