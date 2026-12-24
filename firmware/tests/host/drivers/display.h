#pragma once

// Stands in for the real display when games run on a computer. It draws with the
// real frame buffer, and stops the test when a game draws bitmaps outside of the
// screen.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "engine/color.h"
#include "engine/common.h"
#include "engine/framebuffer.h"
#include "engine/intmath.h"

class Display {
private:
    FrameBuffer frameBuffer = FrameBuffer(DISPLAY_WIDTH, DISPLAY_HEIGHT);

    void check(bool ok, const char *text) {
        if(!ok) {
            printf("Display: %s\n", text);
            abort();
        }
    }
public:
    uint16_t activeX = 0, activeWidth = DISPLAY_WIDTH;

    void setActiveColumns(uint16_t x, uint16_t width) {
        this->activeX = x;
        this->activeWidth = width;
    }
    Color *getRow(int y) {
        this->check(y >= 0 && y < DISPLAY_HEIGHT, "row outside of the screen");
        return this->frameBuffer.getRow(y);
    }
    Color getPixel(int x, int y) { return this->getRow(y)[x]; }
    void clear(Color c) { this->frameBuffer.clear(c); }
    void drawBitmapRow(Vec2 pos, int width, const Color *c) {
        this->check(pos.x >= 0 && width >= 0 && pos.x + width <= DISPLAY_WIDTH, "bitmap outside of the screen");
        this->check(pos.y >= 0 && pos.y < DISPLAY_HEIGHT, "bitmap outside of the screen");
        this->frameBuffer.drawBitmapRow(pos, width, c);
    }
    void fillRect(Rect2 rect, const Color &c, uint8_t alpha = 255) { this->frameBuffer.fillRect(rect, c, alpha); }
    void setPixel(Vec2 pos, const Color &c, uint8_t alpha = 255) { this->frameBuffer.setPixel(pos, c, alpha); }
    void hLine(Vec2 pos, int width, const Color &c, uint8_t alpha = 255) { this->frameBuffer.hLine(pos, width, c, alpha); }
    void vLine(Vec2 pos, int height, const Color &c, uint8_t alpha = 255) { this->frameBuffer.vLine(pos, height, c, alpha); }
    void rect(Rect2 rect, const Color &c, uint8_t alpha = 255) { this->frameBuffer.rect(rect, c, alpha); }

    // Saves the screen as a picture in PPM format
    void save(const char *path) {
        FILE *file = fopen(path, "wb");
        this->check(file != NULL, "cannot write the picture");
        fprintf(file, "P6 %d %d 255\n", DISPLAY_WIDTH, DISPLAY_HEIGHT);
        for (int i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++) {
            const Color &c = this->frameBuffer.buffer[i];
            uint8_t rgb[3] = {(uint8_t)(c.Colors.red << 3), (uint8_t)(c.Colors.green << 2), (uint8_t)(c.Colors.blue << 3)};
            fwrite(rgb, 1, 3, file);
        }
        fclose(file);
    }
};
