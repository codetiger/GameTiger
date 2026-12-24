#include "engine/framebuffer.h"

#include <stdio.h>
#include <stdlib.h>
#include <algorithm>

#include "hardware/irq.h"
#include "hardware/structs/scb.h"
#include "hardware/sync.h"

#include "engine/common.h"

// The drawing functions run from RAM, as the flash is slow

FrameBuffer::FrameBuffer(uint16_t width, uint16_t height) {
    printf("[FrameBuffer] loading...\n");
    this->buffer = new Color[width * height];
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

        __wfe(); // Sleep until the next row is finished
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
    this->waitForAll();
    this->fillColor = c;
    this->fillRow(this->buffer, DISPLAY_HEIGHT*DISPLAY_WIDTH);
}

void __not_in_flash_func(FrameBuffer::setPixel)(Vec2 pos, const Color &c, uint8_t alpha) {
    if (alpha == 0 || pos.x < 0 || pos.x >= DISPLAY_WIDTH || pos.y < 0 || pos.y >= DISPLAY_HEIGHT)
        return;

    this->waitForRow(pos.y);
    int index = (pos.y * DISPLAY_WIDTH) + pos.x;
    if(alpha > 250)
        this->buffer[index] = c;
    else
        this->buffer[index].mix(c, alpha);
}

void __not_in_flash_func(FrameBuffer::drawBitmapRow)(Vec2 pos, int width, Color *c) {
    this->copyRow(this->getRow(pos.y) + pos.x, c, width);
}

void __not_in_flash_func(FrameBuffer::fillRect)(Rect2 rect, const Color &c, uint8_t alpha) {
    if(alpha == 0 || rect.x >= DISPLAY_WIDTH || rect.y >= DISPLAY_HEIGHT || rect.x + rect.w < 0 || rect.y + rect.h < 0)
        return;

    int left = std::max((int)rect.x, 0), right = std::min(rect.x + rect.w, DISPLAY_WIDTH);
    int top = std::max((int)rect.y, 0), bottom = std::min(rect.y + rect.h, DISPLAY_HEIGHT);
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
    this->hLine(Vec2(rect.x, rect.y), rect.w, c, alpha);
    this->hLine(Vec2(rect.x, rect.y + rect.h), rect.w, c, alpha);
    this->vLine(Vec2(rect.x, rect.y), rect.h, c, alpha);
    this->vLine(Vec2(rect.x + rect.w, rect.y), rect.h, c, alpha);
}

void FrameBuffer::line(Vec2 p0, Vec2 p1, const Color &c, uint8_t alpha) {
   	bool yLonger = false;
	int shortLen = p1.y - p0.y;
	int longLen = p1.x - p0.x;
	if(abs(shortLen) > abs(longLen)) {
		int temp = shortLen;
		shortLen = longLen;
		longLen = temp;
		yLonger = true;
	}

	int decInc = (longLen == 0) ? 0 : ((shortLen << 16) / longLen);
	if (yLonger) {
		if (longLen > 0) {
			longLen += p0.y;
			for (int j = 0x8000 + (p0.x<<16); p0.y <= longLen; ++p0.y) {
                this->setPixel(Vec2(j >> 16, p0.y), c, alpha);
				j += decInc;
			}
			return;
		}
		longLen += p0.y;
		for (int j = 0x8000 + (p0.x<<16); p0.y >= longLen; --p0.y) {
            this->setPixel(Vec2(j >> 16, p0.y), c, alpha);
			j -= decInc;
		}
		return;	
	}

	if (longLen > 0) {
		longLen += p0.x;
		for (int j = 0x8000 + (p0.y<<16); p0.x <= longLen; ++p0.x) {
            this->setPixel(Vec2(p0.x, j >> 16), c, alpha);
			j += decInc;
		}
		return;
	}
	longLen += p0.x;
	for (int j = 0x8000 + (p0.y<<16); p0.x >= longLen; --p0.x) {
        this->setPixel(Vec2(p0.x, j >> 16), c, alpha);
		j -= decInc;
	}
}

void FrameBuffer::triangle(Vec2 p0, Vec2 p1, Vec2 p2, const Color &c, uint8_t alpha) {
    this->line(p0, p1, c, alpha);
    this->line(p1, p2, c, alpha);
    this->line(p2, p0, c, alpha);
}

void FrameBuffer::fillTriangle(Vec2 p0, Vec2 p1, Vec2 p2, const Color &c, uint8_t alpha) {
    if(p0.y == p1.y && p0.y == p2.y) return;
    if(p0.y > p1.y) std::swap(p0, p1);
    if(p0.y > p2.y) std::swap(p0, p2);
    if(p1.y > p2.y) std::swap(p1, p2);

    Unit total_height = p2.y - p0.y;
    for (Unit i = 0; i < total_height; i++) { 
        bool second_half = i > p1.y-p0.y || p1.y == p0.y; 
        Unit segment_height = second_half ? p2.y-p1.y : p1.y-p0.y;
        Vec2 A = p0 + ((p2-p0) * i) / total_height;
        Vec2 B; 
        if(second_half)
            B = p1 + ((p2-p1) * (i-p1.y+p0.y)) / segment_height;
        else
            B = p0 + ((p1-p0) * i) / segment_height;

        if (A.x > B.x) std::swap(A, B); 
        this->hLine(Vec2(A.x, p0.y+i), B.x - A.x, c, alpha);
    } 
}
