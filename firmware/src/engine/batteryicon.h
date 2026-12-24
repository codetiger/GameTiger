#ifndef _GAME_TIGER_BATTERYICON_H
#define _GAME_TIGER_BATTERYICON_H

#include "drivers/display.h"

// Draws the battery level in the top right corner. It does not clear what is
// behind it, so a screen must draw its background there on every frame.
void drawBatteryIcon(Display *display);

#endif
