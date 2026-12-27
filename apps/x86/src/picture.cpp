#include "picture.h"

namespace x86 {
namespace {
constexpr int kEdge = 48; // How close the pointer may get to the edge of the visible part

int limit(int value, int low, int high) { return value < low ? low : value > high ? high : value; }
// Moves the visible part only as far as necessary
int follow(int start, int pointer, int size, int whole) {
    if (whole <= size) return (whole - size) / 2;
    return limit(limit(start, pointer - size + kEdge, pointer - kEdge), 0, whole - size);
}
constexpr uint32_t kFields = 0x07e0f81f; // A color with space between its parts
constexpr uint32_t separate(uint16_t color) { return (color | static_cast<uint32_t>(color) << 16) & kFields; }
}

void Picture::show(bool isZoomed, int lines) {
    if (isZoomed == isZoomed_ && lines == lines_) return;
    if (isZoomed != isZoomed_) isCentered_ = true;
    isZoomed_ = isZoomed;
    lines_ = lines;
    isMoved_ = true;
}
void Picture::followPointer() {
    int x, y;
    if (distance_ == 0 || !display_.lastChange(x, y)) return;
    // Something else can be drawn at the same time, but not everywhere
    const int far = distance_ * 5 + 40, moved = (x < pointerX_ ? pointerX_ - x : x - pointerX_) + (y < pointerY_ ? pointerY_ - y : y - pointerY_);
    if (moved > far && distance_ < 200) return;
    pointerX_ = x;
    pointerY_ = y;
    distance_ = 0;
}
bool Picture::begin() {
    const int width = display_.width(), height = display_.height(), left = left_, top = top_;
    if (width != width_ || height != height_) {
        width_ = width;
        height_ = height;
        pointerX_ = width / 2;
        pointerY_ = height / 2;
        isMoved_ = isCentered_ = true;
    }
    followPointer();
    const bool isHalf = !isZoomed_ && width > kWidth, isLow = !isZoomed_ && height > kHeight;
    shownHeight_ = !isLow ? height : height == 400 ? 200 : kHeight;
    const int pointerLine = isLow ? pointerY_ * shownHeight_ / height : pointerY_;
    if (isCentered_) {
        left_ = pointerX_ - kWidth / 2;
        top_ = pointerLine - lines_ / 2;
        isCentered_ = false;
    }
    left_ = isHalf ? (width / 2 - kWidth) / 2 : follow(left_, pointerX_, kWidth, width) & ~7;
    top_ = follow(top_, pointerLine, lines_, shownHeight_);
    if (left != left_ || top != top_) isMoved_ = true;
    if (isMoved_) display_.redraw();
    isMoved_ = false;
    return display_.beginFrame();
}
bool Picture::isLineChanged(int line) const {
    if (!isInside(line)) return display_.isRedrawn();
    const int source = sourceLine(line);
    return display_.isLineChanged(source) || (shownHeight_ < height_ && display_.isLineChanged(source + 1));
}
void Picture::compose(int line, uint16_t *colors) {
    for (int i = 0; i < kWidth; ++i) colors[i] = 0;
    if (!isInside(line)) return;
    const int source = sourceLine(line);
    const bool isHalf = !isZoomed_ && width_ > kWidth;
    const int visible = isHalf ? width_ / 2 : width_, start = left_ > 0 ? left_ : 0, border = left_ < 0 ? -left_ : 0;
    const int count = visible - start < kWidth - border ? visible - start : kWidth - border;
    uint16_t *target = colors + border;
    uint16_t pixels[8];
    if (!isHalf) {
        display_.selectLine(source);
        for (int i = 0; i + 8 <= count; i += 8) display_.readColors((start + i) / 8, target + i);
        return;
    }
    // The average of two pixels and, if the picture is also too high, two lines
    uint32_t sums[4];
    const bool isTall = shownHeight_ < height_;
    const uint32_t first = display_.lineAddress(source), second = isTall ? display_.lineAddress(source + 1) : first;
    for (int i = 0; i + 4 <= count; i += 4) {
        const int cell = (start + i) / 4;
        display_.selectAddress(first);
        display_.readColors(cell, pixels);
        for (int j = 0; j < 4; ++j) sums[j] = separate(pixels[j * 2]) + separate(pixels[j * 2 + 1]);
        if (isTall) {
            display_.selectAddress(second);
            display_.readColors(cell, pixels);
            for (int j = 0; j < 4; ++j) sums[j] += separate(pixels[j * 2]) + separate(pixels[j * 2 + 1]);
        }
        for (int j = 0; j < 4; ++j) {
            const uint32_t color = sums[j] >> (isTall ? 2 : 1) & kFields;
            target[i + j] = color | color >> 16;
        }
    }
}
}
