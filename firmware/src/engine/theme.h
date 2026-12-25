#ifndef _GAME_TIGER_THEME_H
#define _GAME_TIGER_THEME_H

#include <initializer_list>

#include "drivers/display.h"
#include "engine/color.h"
#include "engine/font.h"

// The common look of the menus

constexpr Color THEME_BACKGROUND(22, 24, 44);
constexpr Color THEME_BAR(14, 15, 30);
constexpr Color THEME_PANEL(38, 42, 74);
constexpr Color THEME_SELECTED(64, 70, 120);
constexpr Color THEME_HIGHLIGHT(255, 190, 60);
constexpr Color THEME_TEXT(244, 244, 250);
constexpr Color THEME_INK(14, 15, 30); // Text on the highlight
constexpr Color THEME_OUTLINE(8, 8, 16); // Of dialogs, like the lines of the icons
constexpr Color THEME_DIM(178, 184, 220);

// The space between the bars at the top and at the bottom
#define CONTENT_TOP 30
#define CONTENT_BOTTOM 220

struct KeyHint {
    const char *key, *action;
};

// Fills an area with round corners that have smooth edges
void fillRoundRect(Display *display, Rect2 rect, int radius, Color color);
// Shapes with smooth edges, for games. All positions and sizes are in 1/16 pixels, and
// not over 16000. A line has round ends.
void drawLine(Display *display, int x1, int y1, int x2, int y2, int width, Color color);
// The line goes around the radius. It starts at the top and goes on clockwise to an end
// with this direction, as a vector of about 1024. Without one, the ring is closed.
void drawRing(Display *display, int x, int y, int radius, int width, Color color, bool isClosed = true, int endX = 0, int endY = 0);
// A selected panel has the color of the highlight. Text on it needs THEME_INK.
void drawPanel(Display *display, Rect2 rect, int radius, bool selected);
// A panel over a game, with a black outline like the icons
void drawDialog(Display *display, Rect2 rect, int radius);
// A text in a panel in the middle of the screen
void drawMessage(Display *display, std::string_view text);
// Clears the screen, and writes the title in the top left corner. The battery is on
// the right.
void drawTitle(Display *display, std::string_view title);
// Shows at the bottom what the keys do
void drawKeyHints(Display *display, std::initializer_list<KeyHint> hints);

#endif
