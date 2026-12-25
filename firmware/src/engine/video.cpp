#include "engine/video.h"

#include "engine/common.h"

// The bits of the colors with space between them, to calculate with all three at once
#define SPREAD_MASK 0x07e0f81fu

static inline uint32_t spreadColor(uint32_t color) {
    return (color | color << 16) & SPREAD_MASK;
}

// About two thirds of a and one third of b
static inline uint16_t between(uint32_t a, uint32_t b) {
    const uint32_t mixed = ((a * 21 + b * 11) >> 5) & SPREAD_MASK;
    return mixed | mixed >> 16;
}

const uint16_t *drawVideoRow(const uint16_t *data, Color *pixels) {
    static_assert(sizeof(Color) == sizeof(uint16_t));
    uint16_t *dest = &pixels->value;
    for (int group = 0; group < DISPLAY_WIDTH / VIDEO_BLOCK / 8; group++, dest += 8 * VIDEO_BLOCK) {
        uint32_t modes = *data++;
        for (uint16_t *block = dest; modes != 0; modes >>= 2, block += VIDEO_BLOCK) {
            const uint32_t mode = modes & 3;
            if(mode == 0)
                continue;
            uint16_t colors[4];
            uint16_t *row = block;
            colors[0] = *data++;
            if(mode == 1) {
                for (int y = 0; y < VIDEO_BLOCK; y++, row += DISPLAY_WIDTH)
                    row[0] = row[1] = row[2] = row[3] = colors[0];
                continue;
            }
            colors[1] = *data++;
            uint32_t bits = *data++;
            if(mode == 2) {
                for (int y = 0; y < VIDEO_BLOCK; y++, row += DISPLAY_WIDTH, bits >>= 4) {
                    row[0] = colors[bits & 1];
                    row[1] = colors[bits >> 1 & 1];
                    row[2] = colors[bits >> 2 & 1];
                    row[3] = colors[bits >> 3 & 1];
                }
                continue;
            }
            bits |= (uint32_t)*data++ << 16;
            const uint32_t first = spreadColor(colors[0]), second = spreadColor(colors[1]);
            colors[2] = between(first, second);
            colors[3] = between(second, first);
            for (int y = 0; y < VIDEO_BLOCK; y++, row += DISPLAY_WIDTH, bits >>= 8) {
                row[0] = colors[bits & 3];
                row[1] = colors[bits >> 2 & 3];
                row[2] = colors[bits >> 4 & 3];
                row[3] = colors[bits >> 6 & 3];
            }
        }
    }
    return data;
}
