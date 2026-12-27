#include "engine/theme.h"

#include <stdlib.h>
#include <algorithm>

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
    int first = radius; // Each row starts at or before the one above it
    for (int y = 0; y < radius; y++) {
        while(first > 0 && getCornerAlpha(first - 1, y, radius) > 0)
            first--;
        int x = first;
        for (uint8_t alpha = 0; x < radius && (alpha = getCornerAlpha(x, y, radius)) < 255; x++)
            for (int py : {rect.y + y, bottom - y}) {
                display->setPixel(Vec2(rect.x + x, py), color, alpha);
                display->setPixel(Vec2(right - x, py), color, alpha);
            }
        display->fillRect(Rect2(rect.x + x, rect.y + y, rect.w - 2 * x, 1), color);
        display->fillRect(Rect2(rect.x + x, bottom - y, rect.w - 2 * x, 1), color);
    }
}

static int squareRoot(uint32_t value) {
    uint32_t root = 0;
    for (uint32_t bit = 1u << 30; bit != 0; bit >>= 2) {
        if(value >= root + bit) {
            value -= root + bit;
            root = (root >> 1) + bit;
        } else
            root >>= 1;
    }
    return root;
}

// How much of a pixel is covered, from 0 to 16, if the edge is this far outside of its middle
static int getCover(int distance) {
    return std::max(std::min(distance + 8, 16), 0);
}

static int getDotCover(int x, int y, int radius) {
    if(abs(x) > radius + 8 || abs(y) > radius + 8)
        return 0;
    return getCover(radius - squareRoot(x * x + y * y));
}

// The largest numbers of these shapes just fit into 32 bits, as 64 are slow on the RP2040.
// Only pixels at an edge need a square root or a division.

// Calls getPixelCover with the middle of each pixel in the area. Before each row,
// limitRow can move its left and right end closer together.
template <class F, class G>
static void drawShape(Display *display, int left, int top, int right, int bottom, Color color, F limitRow, G getPixelCover) {
    const Area &area = display->getArea();
    // Rounds down, also below 0
    const int firstY = std::max((top - 8) >> 4, area.top), lastY = std::min((bottom + 8) >> 4, area.bottom - 1);
    for (int y = firstY; y <= lastY; y++) {
        int rowLeft = left - 8, rowRight = right + 8;
        limitRow(y * 16 + 8, rowLeft, rowRight);
        const int firstX = std::max(rowLeft >> 4, area.left), lastX = std::min(rowRight >> 4, area.right - 1);
        for (int x = firstX; x <= lastX; x++) {
            int cover = getPixelCover(x * 16 + 8, y * 16 + 8);
            const int start = x;
            while(cover == 16 && ++x <= lastX)
                cover = getPixelCover(x * 16 + 8, y * 16 + 8);
            if(x > start)
                display->fillRect(Rect2(start, y, x - start, 1), color);
            if(cover > 0 && x <= lastX)
                display->setPixel(Vec2(x, y), color, cover * 255 / 16);
        }
    }
}

void drawLine(Display *display, int x1, int y1, int x2, int y2, int width, Color color) {
    if(width <= 0)
        return;
    const int radius = width / 2, dx = x2 - x1, dy = y2 - y1;
    const int square = dx * dx + dy * dy;
    const int length = squareRoot(square);
    const int outside = (radius + 8) * length + length, inside = (radius - 8) * length;
    drawShape(display, std::min(x1, x2) - radius, std::min(y1, y2) - radius, std::max(x1, x2) + radius, std::max(y1, y2) + radius, color, [=](int y, int &left, int &right) {
        // Most pixels around a diagonal line are far away from it
        if(dy == 0)
            return;
        const int middle = (y - y1) * dx / dy, reach = outside / abs(dy) + 16;
        left = std::max(left, x1 + middle - reach);
        right = std::min(right, x1 + middle + reach);
    }, [=](int x, int y) {
        const int across = abs((x - x1) * dy - (y - y1) * dx);
        if(across > outside)
            return 0;
        const int along = (x - x1) * dx + (y - y1) * dy;
        if(along <= 0 || length == 0)
            return getDotCover(x - x1, y - y1, radius);
        if(along >= square)
            return getDotCover(x - x2, y - y2, radius);
        return across <= inside ? 16 : getCover(radius - across / length);
    });
}

void drawRing(Display *display, int x, int y, int radius, int width, Color color, bool isClosed, int endX, int endY) {
    if(width <= 0 || radius <= 0)
        return;
    const int half = width / 2, outer = radius + half, inner = std::max(radius - half, 0);
    const int far = (outer + 8) * (outer + 8), near = inner > 8 ? (inner - 8) * (inner - 8) : 0;
    // Between these, a pixel is covered completely
    const int full = half > 8 ? (inner + 9) * (inner + 9) : far + 1, fullEnd = (outer - 8) * (outer - 8);
    const int dotX = radius * endX / 1024, dotY = radius * endY / 1024;
    drawShape(display, x - outer, y - outer, x + outer, y + outer, color, [=](int py, int &left, int &right) {
        const int reach = squareRoot(std::max(far - (py - y) * (py - y), 0)) + 16;
        left = std::max(left, x - reach);
        right = std::min(right, x + reach);
    }, [=](int px, int py) {
        const int dx = px - x, dy = py - y;
        const int square = dx * dx + dy * dy;
        if(square > far || square < near)
            return 0;
        // Clockwise from the top, and before the end
        const bool isRight = dx >= 0, isBefore = dx * endY - dy * endX >= 0;
        if(isClosed || (endX >= 0 ? isRight && isBefore : isRight || isBefore))
            return square >= full && square <= fullEnd ? 16 : getCover(half - abs(squareRoot(square) - radius));
        return std::max(getDotCover(dx, dy + radius, half), getDotCover(dx - dotX, dy - dotY, half));
    });
}

void drawPanel(Display *display, Rect2 rect, int radius, bool selected) {
    fillRoundRect(display, rect, radius, selected ? THEME_HIGHLIGHT : THEME_PANEL);
}

void drawDialog(Display *display, Rect2 rect, int radius) {
    fillRoundRect(display, rect, radius, THEME_OUTLINE);
    fillRoundRect(display, Rect2(rect.x + 3, rect.y + 3, rect.w - 6, rect.h - 6), radius - 3, THEME_PANEL);
}

void drawMessage(Display *display, std::string_view text) {
    // Wider for a long text
    const int margin = std::max(std::min((DISPLAY_WIDTH - getTextWidth(normalFont, text)) / 2 - 10, 20), 0);
    drawPanel(display, Rect2(margin, 88, DISPLAY_WIDTH - 2 * margin, 68), 10, false);
    drawText(display, normalFont, text, DISPLAY_WIDTH / 2, 110, THEME_TEXT, Align::CENTER);
}

void drawTitle(Display *display, std::string_view title) {
    display->clear(THEME_BACKGROUND);
    drawText(display, normalFont, title, 12, 3, THEME_TEXT);
}

void drawKeyHints(Display *display, std::initializer_list<KeyHint> hints) {
    display->fillRect(Rect2(0, CONTENT_BOTTOM, DISPLAY_WIDTH, DISPLAY_HEIGHT - CONTENT_BOTTOM), THEME_BACKGROUND);
    int x = 12;
    for (const KeyHint &hint : hints) {
        const int width = getTextWidth(smallFont, hint.key) + 10;
        fillRoundRect(display, Rect2(x, CONTENT_BOTTOM + 3, width, 14), 7, THEME_SELECTED);
        drawText(display, smallFont, hint.key, x + 5, CONTENT_BOTTOM + 1, THEME_TEXT);
        x += width + 5;
        drawText(display, smallFont, hint.action, x, CONTENT_BOTTOM + 1, THEME_DIM);
        x += getTextWidth(smallFont, hint.action) + 14;
    }
}
