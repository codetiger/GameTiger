#ifndef _GAME_TIGER_TEXT_H
#define _GAME_TIGER_TEXT_H

#include <stdint.h>
#include <string_view>

#include "drivers/display.h"
#include "engine/font.h"

// A text that ends in a number. Use this instead of std::string, as the library
// code for that brings in exceptions, which take several KB of RAM.
class NumberText
{
private:
    char text[32];

public:
    NumberText(const char *prefix, uint32_t number);
    operator std::string_view() const { return this->text; }
};

// Draws text in white with a black outline, with its left side, center or right
// side at x. This font only has letters, digits, dots and dashes, and other
// characters leave a space. The ones in font.h have more, and smooth edges.
void drawText(Display *display, std::string_view text, int x, int y, Align align = Align::LEFT, uint8_t scale = 1, uint8_t alpha = 255);

// Draws text in the middle of the screen
void drawTextCentered(Display *display, std::string_view text, int y, uint8_t scale = 1, uint8_t alpha = 255);

#endif
