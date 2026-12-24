#include "engine/image.h"

#include <algorithm>

#include "pico/platform.h"

#include "engine/common.h"

// Position of a character in the font sprite sheet, or -1 if it is not there
static int findChar(char c) {
    if(c >= '0' && c <= '9')
        return c - '0';
    if(c >= 'A' && c <= 'Z')
        return 10 + c - 'A';
    if(c >= 'a' && c <= 'z')
        return 36 + c - 'a';
    return c == ' ' ? 62 : -1;
}

Image::Image(Size2 size, const Color *palette, const uint8_t *alphas, const uint8_t *pixelData, const uint16_t *spriteData)
    : hasIndexedColors(true), palette(palette), alphas(alphas), pixelData(pixelData), spriteData(spriteData), size(size) {}

Image::Image(Size2 size, const uint16_t *pixelData, const uint16_t *spriteData)
    : hasIndexedColors(false), palette((const Color*)pixelData), spriteData(spriteData), size(size) {}

static_assert(sizeof(Color) == sizeof(uint16_t), "Pixels are read as colors");

// Runs from RAM, as the flash is slow
void __not_in_flash_func(Image::draw)(Display *display, Rect2 destRect, Rect2 spriteRect, uint8_t alpha, bool flipH, bool flipV) {
    const Area &area = display->getArea();
    int left = std::max((int)destRect.x, area.left), right = std::min(destRect.x + destRect.w, area.right);
    int top = std::max((int)destRect.y, area.top), bottom = std::min(destRect.y + destRect.h, area.bottom);
    int width = right - left;
    if(alpha == 0 || width <= 0 || top >= bottom)
        return;

    // Position in the sprite, in 16.16 fixed point
    const uint32_t ONE = 1 << 16;
    uint32_t xStep = (destRect.w == spriteRect.w) ? ONE : (spriteRect.w << 16) / destRect.w;
    uint32_t yStep = (destRect.h == spriteRect.h) ? ONE : (spriteRect.h << 16) / destRect.h;
    uint32_t xStart = (left - destRect.x) * xStep;
    uint32_t yPos = (top - destRect.y) * yStep;

    // Opaque sprites that are not scaled or mirrored can be copied by row
    bool copy = !this->hasIndexedColors && !flipH && xStep == ONE && alpha > 250;
    const Color *colors = this->palette;
    const uint8_t *alphas = this->alphas;

    for (int y = top; y < bottom; y++, yPos += yStep) {
        int row = yPos >> 16;
        if(flipV)
            row = spriteRect.h - 1 - row;
        int offset = (spriteRect.y + row) * this->size.w + spriteRect.x;

        if(copy) {
            display->drawBitmapRow(Vec2(left, y), width, &colors[offset + (xStart >> 16)]);
            continue;
        }

        Color *dest = display->getRow(y) + left;
        Color *end = dest + width;
        uint32_t xPos = xStart;
        int step = xStep;
        if(flipH) {
            xPos = (spriteRect.w << 16) - 1 - xStart;
            step = -step;
        }
        if(this->hasIndexedColors) {
            const uint8_t *src = &this->pixelData[offset];
            for (; dest < end; dest++, xPos += step) {
                uint8_t index = src[xPos >> 16];
                uint8_t a = alphas[index];
                if(a > alpha)
                    a = alpha;
                if(a > 250)
                    *dest = colors[index];
                else if(a != 0)
                    dest->mix(colors[index], a);
            }
        } else {
            const Color *src = &colors[offset];
            for (; dest < end; dest++, xPos += step) {
                if(alpha > 250)
                    *dest = src[xPos >> 16];
                else
                    dest->mix(src[xPos >> 16], alpha);
            }
        }
    }
}

void Image::drawSprite(Display *display, uint16_t index, Vec2 destPos, bool flipH, bool flipV) {
    this->drawSprite(display, index, destPos, 255, flipH, flipV);
}

void Image::drawSprite(Display *display, uint16_t index, Vec2 destPos, uint8_t alpha, bool flipH, bool flipV) {
    Size2 spriteSize = Size2(this->getSpriteWidth(index), this->getSpriteHeight(index));
    this->drawSprite(display, index, Rect2(destPos, spriteSize), alpha, flipH, flipV);
}

void Image::drawSprite(Display *display, uint16_t index, Rect2 destRect, uint8_t alpha, bool flipH, bool flipV) {
    Rect2 spriteRect = Rect2(this->getSpriteX(index), this->getSpriteY(index), this->getSpriteWidth(index), this->getSpriteHeight(index));
    this->draw(display, destRect, spriteRect, alpha, flipH, flipV);
}

uint16_t Image::getSpriteX(uint16_t index) {
    return this->spriteData[index*4+0];
}

uint16_t Image::getSpriteY(uint16_t index) {
    return this->spriteData[index*4+1];
}

uint16_t Image::getSpriteWidth(uint16_t index) {
    return this->spriteData[index*4+2];
}

uint16_t Image::getSpriteHeight(uint16_t index) {
    return this->spriteData[index*4+3];
}

void Image::drawText(Display *display, std::string_view text, Vec2 destPos, uint8_t alpha, uint8_t scaleRatio) {
    for (char c : text) {
        int i = findChar(c);
        if(c == '.' || c == '-') {
            // White with a black outline, like the font
            uint8_t w = c == '.' ? 2 : 4;
            uint8_t y = c == '.' ? 9 : 6;
            display->fillRect(Rect2(destPos.x, destPos.y + (y - 1) * scaleRatio, (w + 2) * scaleRatio, 4 * scaleRatio), BLACKCOLOR, alpha);
            display->fillRect(Rect2(destPos.x + scaleRatio, destPos.y + y * scaleRatio, w * scaleRatio, 2 * scaleRatio), WHITECOLOR, alpha);
        } else if(c != ' ' && i >= 0) {
            Size2 spriteSize = Size2(this->getSpriteWidth(i), this->getSpriteHeight(i));
            this->drawSprite(display, i, Rect2(destPos, spriteSize*scaleRatio), alpha);
        }
        destPos.x += this->getCharWidth(c) * scaleRatio;
    }
}

// The font has only letters and digits. A dot and a dash are drawn as
// rectangles, and any other character leaves a space.
uint16_t Image::getCharWidth(char c) {
    if(c == '.')
        return 3;
    if(c == '-')
        return 5;
    int i = findChar(c);
    return this->getSpriteWidth(i >= 0 ? i : findChar(' ')) - 1;
}

uint16_t Image::getTextWidth(std::string_view text, uint8_t scaleRatio) {
    uint16_t width = 0;
    for (char c : text)
        width += this->getCharWidth(c) * scaleRatio;
    return width;
}
