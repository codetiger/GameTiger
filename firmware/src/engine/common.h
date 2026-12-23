#ifndef _GAME_TIGER_COMMON_H
#define _GAME_TIGER_COMMON_H

#include <stddef.h>
#include <stdint.h>

#include "engine/color.h"

#define DISPLAY_WIDTH 320
#define DISPLAY_HEIGHT 240

#define ENABLE_BATTERY_MONITOR

using timetype = uint32_t;

enum GameState {WAITING, PLAYING, PAUSED, LOST};

timetype getTime();
uint16_t getTimeDiffMS(timetype start);

// Largest block malloc is sure to have. The SDK panics when malloc fails, so
// check this before large allocations.
size_t getFreeMemory();

extern Color BLACKCOLOR;
extern Color WHITECOLOR;
extern Color REDCOLOR;
extern Color GREENCOLOR;

#endif
