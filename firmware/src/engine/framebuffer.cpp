#include "engine/framebuffer.h"

#include <stdio.h>
#include <algorithm>

#include "hardware/irq.h"
#include "hardware/structs/scb.h"
#include "hardware/sync.h"

#include "engine/common.h"

// The drawing functions run from RAM, as the flash is slow

FrameBuffer::FrameBuffer(uint16_t width, uint16_t height) {
    printf("[FrameBuffer] loading...\n");
    this->buffer = new Color[width * height];
    this->useWholeScreen();
    this->freeRows = DISPLAY_HEIGHT;
    this->sendTop = 0;
    this->sendBottom = DISPLAY_HEIGHT - 1;
    // Let a pending interrupt wake the processor without a handler
    scb_hw->scr |= M0PLUS_SCR_SEVONPEND_BITS;

    this->dmaCopyChannel = dma_claim_unused_channel(true);
    dma_channel_config config = dma_channel_get_default_config(this->dmaCopyChannel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_16);
    channel_config_set_read_increment(&config, true);
    channel_config_set_write_increment(&config, true);
    dma_channel_set_config(this->dmaCopyChannel, &config, false);

    this->dmaFillChannel = dma_claim_unused_channel(true);
    config = dma_channel_get_default_config(this->dmaFillChannel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_16);
    channel_config_set_read_increment(&config, false);
    channel_config_set_write_increment(&config, true);
    dma_channel_set_config(this->dmaFillChannel, &config, false);
    dma_channel_set_read_addr(this->dmaFillChannel, &this->fillColor, false);

    printf("[FrameBuffer] Done\n");
}

FrameBuffer::~FrameBuffer() {
    delete[] this->buffer;
}

void FrameBuffer::useWholeScreen() {
    this->area = {0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT};
    this->origin = this->buffer;
    this->stride = this->lineStride = DISPLAY_WIDTH;
    this->lines = DISPLAY_HEIGHT;
}

uint8_t *FrameBuffer::startPicture(int width, int lines, const Area &corner, size_t *freeSize) {
    this->clear(BLACKCOLOR);
    this->lines = lines;
    this->lineStride = (width + 1) & ~1; // The checksum reads two pixels at once
    this->area = corner;
    this->stride = corner.right - corner.left;
    Color *cornerStart = this->buffer + lines * this->lineStride;
    this->origin = cornerStart - corner.top * this->stride - corner.left;

    // The rest is aligned like memory from malloc
    size_t used = (lines * this->lineStride + (corner.bottom - corner.top) * this->stride) * sizeof(Color);
    used = (used + 7) & ~(size_t)7;
    *freeSize = DISPLAY_WIDTH * DISPLAY_HEIGHT * sizeof(Color) - used;
    return (uint8_t*)this->buffer + used;
}

void FrameBuffer::endPicture() {
    this->useWholeScreen();
    this->clear(BLACKCOLOR);
}

void FrameBuffer::startSend(uint dataChannel, uint listChannel, const Color **list, int top, int bottom) {
    this->sendDataChannel = dataChannel;
    this->sendListChannel = listChannel;
    this->sendList = list;
    this->sendTop = top;
    this->sendBottom = bottom;
    this->freeRows = top;
}

void __not_in_flash_func(FrameBuffer::waitForSend)(int y) {
    // Rows below the ones being sent are free as well
    if(y > this->sendBottom)
        return;

    while(true) {
        // Clear the signal before looking, so that a row finishing in between
        // still ends the sleep
        dma_hw->ints1 = 1u << this->sendDataChannel;
        irq_clear(DMA_IRQ_1);

        // The list channel is always one row ahead of the finished rows
        int started = (const Color **)dma_hw->ch[this->sendListChannel].read_addr - this->sendList;
        if(started > 0)
            this->freeRows = this->sendTop + started - 1;
        if(this->freeRows > this->sendBottom)
            this->freeRows = DISPLAY_HEIGHT;
        if(y < this->freeRows)
            return;

        // Sleep until the next row is finished. The signal can come just before the
        // list channel moves on. The next row makes up for that, but nothing
        // follows the last one, so do not sleep then.
        if(this->freeRows < this->sendBottom)
            __wfe();
    }
}

// The caller waits for the rows. A transfer only needs its addresses and length,
// the rest of the channel setup never changes.
void __not_in_flash_func(FrameBuffer::copyRow)(Color *dest, const Color *src, uint32_t count) {
    dma_channel_hw_t *dma = &dma_hw->ch[this->dmaCopyChannel];
    dma->read_addr = (uintptr_t)src;
    dma->write_addr = (uintptr_t)dest;
    dma->al1_transfer_count_trig = count;
    while(dma->ctrl_trig & DMA_CH0_CTRL_TRIG_BUSY_BITS)
        tight_loop_contents();
}

void __not_in_flash_func(FrameBuffer::fillRow)(Color *dest, uint32_t count) {
    dma_channel_hw_t *dma = &dma_hw->ch[this->dmaFillChannel];
    dma->write_addr = (uintptr_t)dest;
    dma->al1_transfer_count_trig = count;
    while(dma->ctrl_trig & DMA_CH0_CTRL_TRIG_BUSY_BITS)
        tight_loop_contents();
}

void FrameBuffer::clear(Color c) {
    if(this->hasPicture()) {
        this->fillRect(Rect2(this->area.left, this->area.top, this->area.right - this->area.left, this->area.bottom - this->area.top), c);
        return;
    }
    this->waitForAll();
    this->fillColor = c;
    this->fillRow(this->buffer, DISPLAY_HEIGHT*DISPLAY_WIDTH);
}

void __not_in_flash_func(FrameBuffer::setPixel)(Vec2 pos, const Color &c, uint8_t alpha) {
    if (alpha == 0 || pos.x < this->area.left || pos.x >= this->area.right || pos.y < this->area.top || pos.y >= this->area.bottom)
        return;

    Color *dest = this->getRow(pos.y) + pos.x;
    if(alpha > 250)
        *dest = c;
    else
        dest->mix(c, alpha);
}

void __not_in_flash_func(FrameBuffer::drawBitmapRow)(Vec2 pos, int width, const Color *c) {
    this->copyRow(this->getRow(pos.y) + pos.x, c, width);
}

// Not in RAM, as this mostly waits for fillRow
void FrameBuffer::fillRect(Rect2 rect, const Color &c, uint8_t alpha) {
    if(alpha == 0)
        return;

    int left = std::max((int)rect.x, this->area.left), right = std::min(rect.x + rect.w, this->area.right);
    int top = std::max((int)rect.y, this->area.top), bottom = std::min(rect.y + rect.h, this->area.bottom);
    int width = right - left;
    if(width <= 0)
        return;

    Color color = c;
    this->fillColor = color;
    for (int y = top; y < bottom; y++) {
        Color *dest = this->getRow(y) + left;
        if(alpha <= 250)
            for (int x = 0; x < width; x++)
                dest[x].mix(color, alpha);
        else if(width < 16)
            for (int x = 0; x < width; x++)
                dest[x] = color;
        else
            this->fillRow(dest, width);
    }
}

void FrameBuffer::hLine(Vec2 pos, int width, const Color &c, uint8_t alpha) {
    this->fillRect(Rect2(pos.x, pos.y, width, 1), c, alpha);
}

void FrameBuffer::vLine(Vec2 pos, int height, const Color &c, uint8_t alpha) {
    this->fillRect(Rect2(pos.x, pos.y, 1, height), c, alpha);
}

void FrameBuffer::rect(Rect2 rect, const Color &c, uint8_t alpha) {
    if(rect.w == 0 || rect.h == 0)
        return;
    this->hLine(Vec2(rect.x, rect.y), rect.w, c, alpha);
    this->hLine(Vec2(rect.x, rect.y + rect.h - 1), rect.w, c, alpha);
    this->vLine(Vec2(rect.x, rect.y), rect.h, c, alpha);
    this->vLine(Vec2(rect.x + rect.w - 1, rect.y), rect.h, c, alpha);
}
