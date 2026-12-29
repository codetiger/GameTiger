#include "engine/font.h"

#include <algorithm>

#include "generated/fonts.h"

#define ELLIPSIS "\u2026"

uint32_t nextCharacter(std::string_view &text) {
    const uint8_t first = text[0];
    text.remove_prefix(1);
    if(first < 0x80)
        return first;
    const int count = first >= 0xf0 ? 3 : first >= 0xe0 ? 2 : first >= 0xc0 ? 1 : 0;
    uint32_t character = first & (0x3f >> count);
    for (int i = 0; i < count; i++) {
        if(text.empty() || (text[0] & 0xc0) != 0x80)
            return 0xfffd;
        character = character << 6 | (text[0] & 0x3f);
        text.remove_prefix(1);
    }
    return count == 0 ? 0xfffd : character;
}

// Has to match the characters in sdk/tools/font.py. Returns -1 if there is none.
static int findGlyph(uint32_t character) {
    static const uint16_t extras[] = {0x152, 0x153, 0x2013, 0x2014, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2026, 0x20ac};
    if(character >= 0x20 && character <= 0x7e)
        return character - 0x20;
    if(character >= 0xa0 && character <= 0xff)
        return character - 0xa0 + 95;
    for (size_t i = 0; i < sizeof(extras) / sizeof(extras[0]); i++)
        if(extras[i] == character)
            return 95 + 96 + i;
    return -1;
}

bool hasGlyph(uint32_t character) {
    return findGlyph(character) >= 0;
}

static const Glyph &takeGlyph(const Font &font, std::string_view &text) {
    const int index = findGlyph(nextCharacter(text));
    return font.glyphs[index >= 0 ? index : '?' - 0x20];
}

int getTextWidth(const Font &font, std::string_view text, uint8_t scale) {
    int width = 0;
    while(!text.empty())
        width += takeGlyph(font, text).advance;
    return width * scale;
}

size_t getFittingLength(const Font &font, std::string_view text, int width) {
    std::string_view rest = text;
    size_t length = 0;
    while(!rest.empty()) {
        width -= takeGlyph(font, rest).advance;
        if(width < 0)
            break;
        length = text.size() - rest.size();
    }
    return length;
}

static void drawGlyph(Display *display, const Font &font, const Glyph &glyph, int x, int y, Color color, int scale, uint8_t alpha) {
    const Area &area = display->getArea();
    const int left = std::max(x, area.left), right = std::min(x + glyph.width * scale, area.right);
    const int top = std::max(y, area.top), bottom = std::min(y + glyph.height * scale, area.bottom);
    if(left >= right)
        return;
    const int step = alpha * 17 + 17; // Of 16 levels, to a value of up to 255
    const uint8_t *pixels = font.pixels + glyph.offset;
    for (int row = top; row < bottom; row++) {
        Color *dest = display->getRow(row) + left;
        int index = (row - y) / scale * glyph.width + (left - x) / scale;
        int part = (left - x) % scale; // Of a scaled pixel
        for (int column = left; column < right; column++, dest++) {
            const uint8_t coverage = pixels[index >> 1] >> (index & 1) * 4 & 15;
            if(coverage * step >> 8 > 250)
                *dest = color;
            else if(coverage != 0)
                dest->mix(color, coverage * step >> 8);
            if(++part == scale) {
                part = 0;
                index++;
            }
        }
    }
}

void drawText(Display *display, const Font &font, std::string_view text, int x, int y, Color color, Align align, uint8_t scale, uint8_t alpha) {
    if(align != Align::LEFT) {
        const int width = getTextWidth(font, text, scale);
        x -= align == Align::CENTER ? width / 2 : width;
    }
    while(!text.empty()) {
        const Glyph &glyph = takeGlyph(font, text);
        drawGlyph(display, font, glyph, x + glyph.x * scale, y + glyph.y * scale, color, scale, alpha);
        x += glyph.advance * scale;
    }
}

void drawFittedText(Display *display, const Font &font, std::string_view text, int x, int y, Color color, int width) {
    if(getTextWidth(font, text) <= width) {
        drawText(display, font, text, x, y, color);
        return;
    }
    std::string_view part = text.substr(0, getFittingLength(font, text, width - getTextWidth(font, ELLIPSIS)));
    while(!part.empty() && part.back() == ' ')
        part.remove_suffix(1);
    drawText(display, font, part, x, y, color);
    drawText(display, font, ELLIPSIS, x + getTextWidth(font, part), y, color);
}

int drawWrappedText(Display *display, const Font &font, std::string_view text, int x, int y, Color color, int width, int maxLines) {
    for (int line = 1; line <= maxLines && !text.empty(); line++, y += font.height) {
        if(line == maxLines) {
            drawFittedText(display, font, text, x, y, color, width);
            return y + font.height;
        }
        size_t length = getFittingLength(font, text, width);
        if(length < text.size() && text[length] != ' ') {
            // Cut a word only if it does not fit on its own
            const size_t space = text.substr(0, length).rfind(' ');
            if(space != std::string_view::npos && space > 0)
                length = space;
        }
        length = std::max(length, (size_t)1); // Always ends
        drawText(display, font, text.substr(0, length), x, y, color);
        text.remove_prefix(length);
        while(!text.empty() && text[0] == ' ')
            text.remove_prefix(1);
    }
    return y;
}
