#pragma once

// Stands in for the real display when games run on a computer. It draws into
// memory, and stops the test when a game draws bitmaps outside of the screen.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>

#include "engine/color.h"
#include "engine/common.h"
#include "engine/intmath.h"

class Display {
private:
    Color buffer[DISPLAY_WIDTH * DISPLAY_HEIGHT];

    void check(bool ok, const char *text) {
        if(!ok) {
            printf("Display: %s\n", text);
            abort();
        }
    }
public:
    Color *getRow(int y) {
        this->check(y >= 0 && y < DISPLAY_HEIGHT, "row outside of the screen");
        return &this->buffer[y * DISPLAY_WIDTH];
    }
    void clear(Color c) { std::fill(this->buffer, this->buffer + DISPLAY_WIDTH * DISPLAY_HEIGHT, c); }
    void drawBitmapRow(Vec2 pos, int width, Color *c) {
        this->check(pos.x >= 0 && width >= 0 && pos.x + width <= DISPLAY_WIDTH, "bitmap outside of the screen");
        std::copy(c, c + width, this->getRow(pos.y) + pos.x);
    }
    void fillRect(Rect2 rect, const Color &c, uint8_t alpha = 255) {
        for (int y = std::max((int)rect.y, 0); y < std::min(rect.y + rect.h, DISPLAY_HEIGHT); y++)
            for (int x = std::max((int)rect.x, 0); x < std::min(rect.x + rect.w, DISPLAY_WIDTH); x++) {
                if(alpha > 250)
                    this->getRow(y)[x] = c;
                else
                    this->getRow(y)[x].mix(c, alpha);
            }
    }
    void setPixel(Vec2 pos, const Color &c, uint8_t alpha = 255) { this->fillRect(Rect2(pos.x, pos.y, 1, 1), c, alpha); }
    void hLine(Vec2 pos, int width, const Color &c, uint8_t alpha = 255) { this->fillRect(Rect2(pos.x, pos.y, width, 1), c, alpha); }
    void vLine(Vec2 pos, int height, const Color &c, uint8_t alpha = 255) { this->fillRect(Rect2(pos.x, pos.y, 1, height), c, alpha); }
    void rect(Rect2 rect, const Color &c, uint8_t alpha = 255) {
        this->hLine(Vec2(rect.x, rect.y), rect.w, c, alpha);
        this->hLine(Vec2(rect.x, rect.y + rect.h - 1), rect.w, c, alpha);
        this->vLine(Vec2(rect.x, rect.y), rect.h, c, alpha);
        this->vLine(Vec2(rect.x + rect.w - 1, rect.y), rect.h, c, alpha);
    }

    // Saves the screen as a picture in PPM format
    void save(const char *path) {
        FILE *file = fopen(path, "wb");
        this->check(file != NULL, "cannot write the picture");
        fprintf(file, "P6 %d %d 255\n", DISPLAY_WIDTH, DISPLAY_HEIGHT);
        for (const Color &c : this->buffer) {
            uint8_t rgb[3] = {(uint8_t)(c.Colors.red << 3), (uint8_t)(c.Colors.green << 2), (uint8_t)(c.Colors.blue << 3)};
            fwrite(rgb, 1, 3, file);
        }
        fclose(file);
    }
};
