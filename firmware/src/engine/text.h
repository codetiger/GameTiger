#ifndef _GAME_TIGER_TEXT_H
#define _GAME_TIGER_TEXT_H

#include <stdint.h>
#include <string_view>

#include "drivers/display.h"

enum class Align { LEFT, CENTER, RIGHT };

// Draws text with its left side, center or right side at x. The font has
// letters, digits, dots and dashes. Other characters leave a space.
void drawText(Display *display, std::string_view text, int x, int y, Align align = Align::LEFT, uint8_t scale = 1, uint8_t alpha = 255);

// Draws text in the middle of the screen
void drawTextCentered(Display *display, std::string_view text, int y, uint8_t scale = 1, uint8_t alpha = 255);

#endif
