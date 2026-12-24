#ifndef _GAME_TIGER_COLOR_H
#define _GAME_TIGER_COLOR_H

#include <stdint.h>

#define div_255_fast(x) (((x) + (((x) + 257) >> 8)) >> 8)

typedef struct Color {
    union {
        uint16_t value;
        struct {
            uint16_t red:5;
            uint16_t green:6;
            uint16_t blue:5;
        } Colors;
    };

    constexpr Color() : value(0) {}

    // Red is in the lowest bits, as in Colors
    constexpr Color(uint8_t r, uint8_t g, uint8_t b) : value((r >> 3) | (g >> 2) << 5 | (b >> 3) << 11) {}

    constexpr Color(uint16_t v) : value(v) {}

    // From 0xRRGGBB
    constexpr Color(uint32_t v) : Color((uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v) {}

    Color& operator=(const uint16_t &v) {
        value = v;
        return *this;
    }

    void mix(const Color &c, uint8_t alpha) {
        uint8_t delta = 255 - alpha;
        Colors.red = div_255_fast(c.Colors.red * alpha + Colors.red * delta);
        Colors.green = div_255_fast(c.Colors.green * alpha + Colors.green * delta);
        Colors.blue = div_255_fast(c.Colors.blue * alpha + Colors.blue * delta);
    }

} Color;

#endif
