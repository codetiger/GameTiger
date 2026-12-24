#ifndef _GAME_TIGER_COMMON_H
#define _GAME_TIGER_COMMON_H

#include <stddef.h>
#include <stdint.h>

#include "engine/color.h"

#define DISPLAY_WIDTH 320
#define DISPLAY_HEIGHT 240

using timetype = uint32_t;

timetype getTime();
uint16_t getTimeDiffMS(timetype start);

// Largest block malloc is sure to have. The SDK panics when malloc fails, so
// check this before large allocations.
size_t getFreeMemory();

constexpr Color BLACKCOLOR = Color((uint16_t)0x0);
constexpr Color WHITECOLOR = Color((uint16_t)0xffff);
constexpr Color REDCOLOR = Color(255, 0, 0);
constexpr Color GREENCOLOR = Color(0, 255, 0);

#endif
