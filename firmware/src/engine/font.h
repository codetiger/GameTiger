#ifndef _GAME_TIGER_FONT_H
#define _GAME_TIGER_FONT_H

#include <stdint.h>
#include <string_view>

#include "drivers/display.h"
#include "engine/color.h"

struct Glyph {
    uint16_t offset; // Of its first pixel
    uint8_t width, height;
    int8_t x, y; // From the left end and the top of the line
    uint8_t advance; // Distance to the next character
};

// Fonts with smooth edges: each pixel has four bits for how much of it is covered.
// sdk/tools/font.py creates them.
struct Font {
    uint8_t height; // Of a line
    const Glyph *glyphs;
    const uint8_t *pixels;
};

extern const Font smallFont, normalFont, largeFont;
extern const Font scoreFont; // Only has digits
extern const Font pixelFont; // Has hard edges, and looks good when it is scaled

enum class Align { LEFT, CENTER, RIGHT };

// Takes the next character off a UTF-8 text. Returns 0xfffd for a wrong one.
uint32_t nextCharacter(std::string_view &text);
// Whether the fonts have this character. They have those of most languages of Western
// Europe. A question mark replaces others.
bool hasGlyph(uint32_t character);

int getTextWidth(const Font &font, std::string_view text, uint8_t scale = 1);
// How much of a text to draw so that it fits into the width, in bytes
size_t getFittingLength(const Font &font, std::string_view text, int width);
// Draws one line of text. x is its left side, center or right side, and y its top.
void drawText(Display *display, const Font &font, std::string_view text, int x, int y, Color color,
    Align align = Align::LEFT, uint8_t scale = 1, uint8_t alpha = 255);
// Like drawText, but ends with dots if the text is wider than this
void drawFittedText(Display *display, const Font &font, std::string_view text, int x, int y, Color color, int width);
// Draws a text in as many lines as it needs, but not more than maxLines. Returns the
// y of the next line.
int drawWrappedText(Display *display, const Font &font, std::string_view text, int x, int y, Color color, int width, int maxLines);

#endif
