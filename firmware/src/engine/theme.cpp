#include "engine/theme.h"

#include "engine/common.h"

// How much of a pixel lies inside of a round corner, from 0 to 255. The pixel is
// x and y away from the corner of the area.
static uint8_t getCornerAlpha(int x, int y, int radius) {
    // Looks at 4 x 4 points, in units of 1/8 pixel
    int inside = 0;
    for (int py = 1; py < 8; py += 2)
        for (int px = 1; px < 8; px += 2) {
            const int dx = radius * 8 - x * 8 - px, dy = radius * 8 - y * 8 - py;
            inside += dx * dx + dy * dy <= radius * radius * 64;
        }
    return inside * 255 / 16;
}

void fillRoundRect(Display *display, Rect2 rect, int radius, Color color) {
    display->fillRect(Rect2(rect.x, rect.y + radius, rect.w, rect.h - 2 * radius), color);
    const int right = rect.x + rect.w - 1, bottom = rect.y + rect.h - 1;
    for (int y = 0; y < radius; y++) {
        int x = 0;
        for (uint8_t alpha = 0; x < radius && (alpha = getCornerAlpha(x, y, radius)) < 255; x++)
            for (int py : {rect.y + y, bottom - y}) {
                display->setPixel(Vec2(rect.x + x, py), color, alpha);
                display->setPixel(Vec2(right - x, py), color, alpha);
            }
        display->fillRect(Rect2(rect.x + x, rect.y + y, rect.w - 2 * x, 1), color);
        display->fillRect(Rect2(rect.x + x, bottom - y, rect.w - 2 * x, 1), color);
    }
}

void drawPanel(Display *display, Rect2 rect, int radius, bool selected) {
    if(!selected) {
        fillRoundRect(display, rect, radius, THEME_PANEL);
        return;
    }
    fillRoundRect(display, rect, radius, THEME_HIGHLIGHT);
    fillRoundRect(display, Rect2(rect.x + 2, rect.y + 2, rect.w - 4, rect.h - 4), radius - 2, THEME_SELECTED);
}

void drawTitle(Display *display, std::string_view title) {
    display->clear(THEME_BACKGROUND);
    drawText(display, normalFont, title, 10, 3, THEME_TEXT);
}

void drawKeyHints(Display *display, std::initializer_list<KeyHint> hints) {
    display->fillRect(Rect2(0, CONTENT_BOTTOM, DISPLAY_WIDTH, DISPLAY_HEIGHT - CONTENT_BOTTOM), THEME_BAR);
    int x = 10;
    for (const KeyHint &hint : hints) {
        const int width = getTextWidth(smallFont, hint.key) + 10;
        fillRoundRect(display, Rect2(x, CONTENT_BOTTOM + 3, width, 14), 5, THEME_HIGHLIGHT);
        drawText(display, smallFont, hint.key, x + 5, CONTENT_BOTTOM + 1, THEME_BAR);
        x += width + 5;
        drawText(display, smallFont, hint.action, x, CONTENT_BOTTOM + 1, THEME_TEXT);
        x += getTextWidth(smallFont, hint.action) + 14;
    }
}
