#ifndef _GAME_TIGER_IMAGE_H
#define _GAME_TIGER_IMAGE_H

#include <stdint.h>
#include <string_view>

#include "drivers/display.h"
#include "engine/color.h"
#include "engine/intmath.h"

typedef struct Image
{
private:
    const Color *palette;
    const uint8_t *alphas;
    const uint8_t *pixelData;
    const uint16_t *spriteData;
    Size2 size;

    uint16_t getCharWidth(char c);
    uint16_t getSpriteX(uint16_t index);
    uint16_t getSpriteY(uint16_t index);
    void draw(Display *display, Rect2 destRect, Rect2 spriteRect, uint8_t alpha);
public:
    Image(Size2 size, const Color *palette, const uint8_t *alphas, const uint8_t *pixelData, const uint16_t *spriteData);

    void drawText(Display *display, std::string_view text, Vec2 destPos, uint8_t alpha = 255, uint8_t scaleRatio = 1);
    uint16_t getTextWidth(std::string_view text, uint8_t scaleRatio = 1);

    void drawSprite(Display *display, uint16_t index, Vec2 destPos, uint8_t alpha = 255);
    void drawSprite(Display *display, uint16_t index, Rect2 destRect, uint8_t alpha = 255);
    uint16_t getSpriteWidth(uint16_t index);
    uint16_t getSpriteHeight(uint16_t index);
}Image;

#endif
