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
constexpr Color THEME_DIM(150, 156, 196);

// The space between the bars at the top and at the bottom
#define CONTENT_TOP 30
#define CONTENT_BOTTOM 220

struct KeyHint {
    const char *key, *action;
};

// Fills an area with round corners that have smooth edges
void fillRoundRect(Display *display, Rect2 rect, int radius, Color color);
// A selected panel is brighter and has an outline
void drawPanel(Display *display, Rect2 rect, int radius, bool selected);
// Clears the screen, and writes the title in the top left corner. The battery is on
// the right.
void drawTitle(Display *display, std::string_view title);
// Shows at the bottom what the keys do
void drawKeyHints(Display *display, std::initializer_list<KeyHint> hints);

#endif
