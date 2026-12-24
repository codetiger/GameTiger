#include "engine/text.h"

#include <stdio.h>

#include "engine/assets.h"

void drawText(Display *display, std::string_view text, int x, int y, Align align, uint8_t scale, uint8_t alpha) {
    if(align != Align::LEFT) {
        int width = alphanumfont.getTextWidth(text, scale);
        x -= align == Align::CENTER ? width / 2 : width;
    }
    alphanumfont.drawText(display, text, Vec2(x, y), alpha, scale);
}

void drawTextCentered(Display *display, std::string_view text, int y, uint8_t scale, uint8_t alpha) {
    drawText(display, text, DISPLAY_WIDTH / 2, y, Align::CENTER, scale, alpha);
}

NumberText::NumberText(const char *prefix, uint32_t number) {
    snprintf(this->text, sizeof(this->text), "%s%lu", prefix, (unsigned long)number);
}
