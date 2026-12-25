#ifndef _GAME_TIGER_FRAMEBUFFER_H
#define _GAME_TIGER_FRAMEBUFFER_H

#include "hardware/dma.h"

#include "engine/color.h"
#include "engine/common.h"
#include "engine/intmath.h"

// Columns from left to right - 1 and rows from top to bottom - 1
struct Area {
    int left, top, right, bottom;
};

// The picture of an emulator, which is always as high as the display
struct PictureFormat {
    uint16_t x, width; // On the display
    uint16_t pixels, lines; // In the memory
    uint8_t padding; // Black pixels in front of each line
    // The display makes five columns of every three pixels: one, two and two
    bool isStretched;
};
// Both end at the battery icon. The padding of the first one fills up the last three
// pixels.
constexpr PictureFormat GAME_BOY_PICTURE = {10, 270, 162, 144, 2, true};
constexpr PictureFormat NES_PICTURE = {24, 256, 256, 240, 0, false};
static_assert(GAME_BOY_PICTURE.width == GAME_BOY_PICTURE.pixels / 3 * 5 && GAME_BOY_PICTURE.pixels % 6 == 0);

class FrameBuffer {
private:
    uint dmaFillChannel;
    Color fillColor;

    // The display reads the buffer in the background, from top to bottom. Rows
    // from freeRows to sendBottom still have to be sent, so they must not be
    // changed yet.
    int freeRows;
    int sendTop, sendBottom;
    uint sendDataChannel, sendListChannel;
    const Color **sendList;

    // The drawing functions change only this area. It is the whole screen, or
    // the corner next to a picture. The pixel at x and y is at
    // origin[y * stride + x].
    Area area;
    Color *origin;
    int stride;

    // Lines in the buffer, which are stretched over the height of the display
    int lines, lineStride;
    bool isPicture;

    void useWholeScreen();
    void waitForSend(int y);
    void waitForRow(int y) {
        if(y >= this->freeRows)
            this->waitForSend(y);
    }
    void fillRow(Color *dest, uint32_t count);

public:
    Color *buffer;

    // Tells the frame buffer that the rows from top to bottom are being sent.
    // The list channel gives the data channel one row after the other, starting
    // at list. The data channel must raise DMA interrupt 1 after each row.
    void startSend(uint dataChannel, uint listChannel, const Color **list, int top, int bottom);
    // Waits until all rows have been sent
    void waitForAll() { this->waitForRow(this->sendBottom); }
    // Returns a row to draw to, waiting until it has been sent. Only the pixels
    // inside of the area may be used.
    Color *getRow(int y) {
        this->waitForRow(y);
        return this->origin + y * this->stride;
    }
    const Area &getArea() { return this->area; }

    // Keeps only a picture with this many lines, and a corner of the screen next
    // to it that the drawing functions use. Returns the rest of the buffer, which
    // is free for other use until endPicture.
    uint8_t *startPicture(int width, int lines, const Area &corner, size_t *freeSize);
    // Goes back to the whole screen, which is black then
    void endPicture();
    bool hasPicture() { return this->isPicture; }
    int getLineCount() { return this->lines; }
    // Pixels from one line to the next one, always even
    int getLineStride() { return this->lineStride; }
    // First row of the display that shows the line
    int getLineRow(int line) { return line * DISPLAY_HEIGHT / this->lines; }
    const Color *getSentLine(int line) { return &this->buffer[line * this->lineStride]; }
    // Returns a line to draw to, waiting until it has been sent
    Color *getLine(int line) {
        this->waitForRow(this->getLineRow(line + 1) - 1);
        return &this->buffer[line * this->lineStride];
    }

    FrameBuffer(uint16_t width, uint16_t height);
    ~FrameBuffer();
    
    void clear(Color c);
    void setPixel(Vec2 pos, const Color &c, uint8_t alpha = 255);
    void fillRect(Rect2 rect, const Color &c, uint8_t alpha = 255);
    void hLine(Vec2 pos, int width, const Color &c, uint8_t alpha = 255);
    void vLine(Vec2 pos, int height, const Color &c, uint8_t alpha = 255);
    // Outline that lies inside of the given area
    void rect(Rect2 rect, const Color &c, uint8_t alpha = 255);
};

#endif
