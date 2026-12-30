#ifndef _GAME_TIGER_MENUAPPS_H
#define _GAME_TIGER_MENUAPPS_H

#include <stdint.h>

#include "engine/applink.h"
#include "engine/color.h"
#include "engine/romstore.h"

// A separate program, a .tiger file on the card or in the flash, with its entry on the
// home screen. The file brings its name and icons, see engine/applink.h.
struct MenuApp {
    RomEntry file;
    const uint8_t *flash; // The file, if the firmware brings it, or NULL
    uint32_t flashSize; // Of what is copied to the slot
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

// Finds the programs that the firmware brings, and those on the card if it is ready
// after openStorage. A program on the card replaces one of the firmware with the same
// name, so that a newer version can be tried. Returns a new array, or NULL if there are none.
MenuApp *findApps(int maxCount, int &count, bool hasCard);

// Reads the icon of the selected entry. Returns false if that is not possible.
bool readLargeIcon(const MenuApp &app, uint8_t *pixels);

#endif
