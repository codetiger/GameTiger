#pragma once
#include <stdint.h>
#include "vga.h"

namespace x86 {
// Fits the picture of the VGA card to the display: either all of it, with half the size if it is
// too large, or a part with its real size, which follows the pointer of the mouse
class Picture {
public:
    static constexpr int kWidth = 320, kHeight = 240;
    explicit Picture(Vga &vga) : vga_(vga) {}
    // Everything has to be drawn again after a change of these. The lines are those that the
    // picture has on the display.
    void show(bool isZoomed, int lines);
    bool canZoom() const { return vga_.width() > kWidth || vga_.height() > kHeight; }
    // Tells how far the mouse was moved, as the pointer is drawn soon after that
    void moved(int x, int y) { distance_ += (x < 0 ? -x : x) + (y < 0 ? -y : y); }
    // Starts with a new picture. Returns false if it still looks the same.
    bool begin();
    // Whether a line of the display has to be drawn again
    bool isLineChanged(int line) const;
    void compose(int line, uint16_t *colors);
    int pointerX() const { return pointerX_; }
    int pointerY() const { return pointerY_; }
private:
    Vga &vga_;
    bool isZoomed_ = false, isMoved_ = true, isCentered_ = true;
    int lines_ = kHeight;
    int width_ = 0, height_ = 0; // Of the whole picture
    int shownHeight_ = 0; // The same on the display
    int left_ = 0, top_ = 0; // Of the visible part, negative with a border
    int pointerX_ = 320, pointerY_ = 0, distance_ = 0;

    void followPointer();
    int sourceLine(int line) const { return shownHeight_ == height_ ? line + top_ : (line + top_) * height_ / shownHeight_; }
    bool isInside(int line) const { return line + top_ >= 0 && line + top_ < shownHeight_; }
};
}
