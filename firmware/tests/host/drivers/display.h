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
    uint16_t pictureX = 0, pictureWidth = DISPLAY_WIDTH;

    const PictureFormat *format = NULL;

    uint8_t *startPicture(const PictureFormat &format, size_t *freeSize) {
        this->format = &format;
        this->pictureX = format.x;
        this->pictureWidth = format.width;
        return this->frameBuffer.startPicture(format.pixels, format.lines, {format.x + format.width, 0, DISPLAY_WIDTH, 24}, freeSize);
    }
    void endPicture() {
        this->pictureX = 0;
        this->pictureWidth = DISPLAY_WIDTH;
        this->frameBuffer.endPicture();
    }
    bool hasPicture() { return this->frameBuffer.hasPicture(); }
    Color *getLine(int line) {
        this->check(line >= 0 && line < this->frameBuffer.getLineCount(), "line outside of the picture");
        return this->frameBuffer.getLine(line) + this->format->padding;
    }
    const Area &getArea() { return this->frameBuffer.getArea(); }
    Color *getRow(int y) {
        this->check(y >= this->getArea().top && y < this->getArea().bottom, "row outside of the screen");
        return this->frameBuffer.getRow(y);
    }
    // What the display shows
    Color getPixel(int x, int y) {
        const Area &area = this->getArea();
        if(x >= area.left && x < area.right && y >= area.top && y < area.bottom)
            return this->getRow(y)[x];
        if(x < this->pictureX || x >= this->pictureX + this->pictureWidth)
            return BLACKCOLOR;
        int line = 0;
        while(this->frameBuffer.getLineRow(line + 1) <= y)
            line++;
        int column = x - this->pictureX;
        if(!this->format->isStretched)
            return this->frameBuffer.getLine(line)[column];
        // One, two and two columns for every three pixels
        return this->frameBuffer.getLine(line)[column / 5 * 3 + (column % 5 + 1) / 2];
    }
    void clear(Color c) { this->frameBuffer.clear(c); }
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
            Color c = this->getPixel(i % DISPLAY_WIDTH, i / DISPLAY_WIDTH);
            uint8_t rgb[3] = {(uint8_t)(c.Colors.red << 3), (uint8_t)(c.Colors.green << 2), (uint8_t)(c.Colors.blue << 3)};
            fwrite(rgb, 1, 3, file);
        }
        fclose(file);
    }
};
