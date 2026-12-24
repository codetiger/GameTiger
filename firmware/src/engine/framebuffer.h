#ifndef _GAME_TIGER_FRAMEBUFFER_H
#define _GAME_TIGER_FRAMEBUFFER_H

#include "hardware/dma.h"

#include "engine/color.h"
#include "engine/common.h"
#include "engine/intmath.h"

class FrameBuffer {
private:
    uint dmaCopyChannel;
    uint dmaFillChannel;
    Color fillColor;

    // The display reads the buffer in the background, from top to bottom. Rows
    // from freeRows to sendBottom still have to be sent, so they must not be
    // changed yet.
    int freeRows;
    int sendTop, sendBottom;
    uint sendDataChannel, sendListChannel;
    const Color **sendList;

    void waitForSend(int y);
    void waitForRow(int y) {
        if(y >= this->freeRows)
            this->waitForSend(y);
    }
    void copyRow(Color *dest, const Color *src, uint32_t count);
    void fillRow(Color *dest, uint32_t count);

public:
    Color *buffer;

    // Tells the frame buffer that the rows from top to bottom are being sent.
    // The list channel gives the data channel one row after the other, starting
    // at list. The data channel must raise DMA interrupt 1 after each row.
    void startSend(uint dataChannel, uint listChannel, const Color **list, int top, int bottom);
    // Waits until all rows have been sent
    void waitForAll() { this->waitForRow(this->sendBottom); }
    // Returns a row to draw to, waiting until it has been sent
    Color *getRow(int y) {
        this->waitForRow(y);
        return &this->buffer[y * DISPLAY_WIDTH];
    }

    FrameBuffer(uint16_t width, uint16_t height);
    ~FrameBuffer();
    
    void clear(Color c);
    void setPixel(Vec2 pos, const Color &c, uint8_t alpha = 255);
    void drawBitmapRow(Vec2 pos, int width, Color *c);
    void fillRect(Rect2 rect, const Color &c, uint8_t alpha = 255);
    void hLine(Vec2 pos, int width, const Color &c, uint8_t alpha = 255);
    void vLine(Vec2 pos, int height, const Color &c, uint8_t alpha = 255);
    void rect(Rect2 rect, const Color &c, uint8_t alpha = 255);
    void line(Vec2 p0, Vec2 p1, const Color &c, uint8_t alpha = 255);
    void triangle(Vec2 p0, Vec2 p1, Vec2 p2, const Color &c, uint8_t alpha = 255);
    void fillTriangle(Vec2 p0, Vec2 p1, Vec2 p2, const Color &c, uint8_t alpha = 255);
};

#endif
