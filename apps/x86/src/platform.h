#pragma once
#include <stddef.h>
#include <stdint.h>
#include <initializer_list>
#include "input.h"

namespace x86 {
// What a button does, shown at the bottom
struct Hint { const char *key, *action; };
using Hints = std::initializer_list<Hint>;

class Platform {
public:
    static constexpr int kWidth = 320, kHeight = 240;
    void init();
    uint8_t buttons() const;
    // A page in the look of the firmware. The detail is a smaller line below the text.
    void showPage(const char *title, const char *text, const char *detail, Hints hints);
    // One of the 25 lines of text. The colors are in the high bytes of the cells. With the
    // keyboard, there are only 12 lines, but with larger letters and more space between them.
    static constexpr int kTextHeight = 8, kLargeTextHeight = 10, kKeyboardTop = 120;
    void showText(int line, const uint16_t *cells, bool isLarge);
    void showKeyboard(const Input &input);
    // Below the 25 lines
    static constexpr int kStatusTop = 200;
    void showStatus(Hints upper, Hints lower);
    // A line of pixels
    void showLine(int line, const uint16_t *colors);
    // Over the lowest lines of a picture
    static constexpr int kHintsTop = 220;
    void showHints(Hints hints);
    [[noreturn]] void returnToFirmware();
private:
    int nextLine_ = -1; // That the display expects
    void window(int top, int height);
    void command(uint8_t cmd, const uint8_t *data = nullptr, size_t size = 0);
    void row(const uint16_t *colors);
};
}
