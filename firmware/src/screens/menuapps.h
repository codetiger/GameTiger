#ifndef _GAME_TIGER_MENUAPPS_H
#define _GAME_TIGER_MENUAPPS_H

#include <stdint.h>

#include "engine/applink.h"
#include "engine/color.h"
#include "engine/romstore.h"

// A separate program on the card, a .tiger file, with its entry on the home screen.
// The file brings its name and icons, see engine/applink.h.
struct MenuApp {
    RomEntry file;
    uint32_t id; // Of the file, for Settings::lastTitle
    uint32_t infoStart; // Where its AppInfo is in the file
    RomCopy::Status status; // READY if it can start
    char name[APP_NAME_SIZE];
    char text[APP_TEXT_SIZE];
    uint32_t accent;
    Color palette[256];
    uint8_t alphas[256];
    uint8_t icon[APP_ICON_SIZE * APP_ICON_SIZE];
};

// .tiger files in the folder apps or at the top of the card
extern const RomFormat appFormat;

// Finds the programs on the card, after openStorage. Returns a new array, or NULL if
// there are none.
MenuApp *findApps(int maxCount, int &count);

// Reads the icon of the selected entry. Returns false if that is not possible.
bool readLargeIcon(const MenuApp &app, uint8_t *pixels);

#endif
