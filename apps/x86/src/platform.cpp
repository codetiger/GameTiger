#include "platform.h"
#include <cstring>
#include <initializer_list>
#include "board_config.h"
#include "engine/applink.h"
#include "engine/color.h"
#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "hardware/watchdog.h"
#include "pico/time.h"

namespace x86 {
namespace {
struct Glyph { uint16_t offset; uint8_t width, height; int8_t x, y; uint8_t advance; };
struct Font { uint8_t height; const Glyph *glyphs; const uint8_t *pixels; };
#include "generated/fonts.h"
#include "textfont.h"
// The colors of engine/theme.h, which needs the display driver of the firmware
constexpr Color backgroundColor(22, 24, 44), panelColor(38, 42, 74), selectedColor(64, 70, 120);
constexpr Color highlightColor(255, 190, 60), textColor(244, 244, 250), dimColor(178, 184, 220), inkColor(14, 15, 30);
constexpr int kMargin = 12;
// Of a color screen of a PC
constexpr Color textColors[16] = {
    {0, 0, 0}, {40, 40, 190}, {0, 170, 0}, {0, 170, 170}, {190, 30, 30}, {170, 0, 170}, {170, 85, 0}, {190, 190, 190},
    {90, 90, 90}, {100, 100, 255}, {85, 255, 85}, {85, 255, 255}, {255, 100, 100}, {255, 85, 255}, {255, 255, 85}, {255, 255, 255}
};
// The ends that the lines from B3h to DAh have. Double lines look like single ones.
enum : uint8_t { U = 1, D = 2, L = 4, R = 8 };
constexpr uint8_t boxLines[40] = {
    U|D, U|D|L, U|D|L, U|D|L, D|L, D|L, U|D|L, U|D, D|L, U|L, U|L, U|L, D|L, U|R, U|L|R, D|L|R, U|D|R, L|R, U|D|L|R, U|D|R,
    U|D|R, U|R, D|R, U|L|R, D|L|R, U|D|R, L|R, U|D|L|R, U|L|R, U|L|R, D|L|R, D|L|R, U|R, U|R, D|R, D|R, U|D|L|R, U|D|L|R, U|L, D|R
};
// Whether a pixel of a line or a block has the color of the text, for characters from B0h to DFh
bool isBoxPixel(uint8_t character, int x, int y, int width, int height) {
    const int middleX = (width - 1) / 2, middleY = height / 2;
    if (character < 0xb3) return character == 0xb0 ? !(x & 1) && !(y & 1) && ((x ^ y) & 2) : character == 0xb1 ? (x ^ y) & 1 : (x | y) & 1;
    if (character == 0xdb) return true;
    if (character == 0xdc) return y >= middleY;
    if (character == 0xdd) return x < width / 2;
    if (character == 0xde) return x >= width / 2;
    if (character == 0xdf) return y < middleY;
    const uint8_t ends = boxLines[character - 0xb3];
    return (x == middleX && (y == middleY || (ends & (y < middleY ? U : D)))) || (y == middleY && x != middleX && (ends & (x < middleX ? L : R)));
}
// Other characters that the fonts do not have
uint8_t shownCharacter(uint8_t character) {
    if (character >= 32 && character < 127) return character;
    if (character == 0 || character == 0xff) return ' ';
    switch (character) {
        case 0x10: case 0x1a: return '>';
        case 0x11: case 0x1b: return '<';
        case 0x18: case 0x1e: return '^';
        case 0x19: case 0x1f: return 'v';
        case 0x07: case 0xf9: case 0xfa: case 0xfe: return '*';
        default: return '?';
    }
}
uint16_t line[Platform::kWidth];
uint8_t bytes[Platform::kWidth * 2];

void fill(uint16_t color) { for (auto &pixel : line) pixel = color; }
// Everything below only draws the pixels in one row of the display

// With round corners that have smooth edges, as in engine/theme.cpp
void roundRect(int row, int x, int top, int width, int height, int radius, Color color) {
    const int fromTop = row - top, fromBottom = top + height - 1 - row;
    if (fromTop < 0 || fromBottom < 0) return;
    const int y = fromTop < fromBottom ? fromTop : fromBottom;
    int start = 0;
    for (; y < radius && start < radius; ++start) {
        // Looks at 4 x 4 points, in units of 1/8 pixel
        int inside = 0;
        for (int py = 1; py < 8; py += 2) for (int px = 1; px < 8; px += 2) {
            const int dx = radius * 8 - start * 8 - px, dy = radius * 8 - y * 8 - py;
            inside += dx * dx + dy * dy <= radius * radius * 64;
        }
        if (inside == 16) break;
        for (int at : {x + start, x + width - 1 - start}) {
            Color mixed(line[at]);
            mixed.mix(color, inside * 255 / 16);
            line[at] = mixed.value;
        }
    }
    for (int i = x + start; i < x + width - start; ++i) line[i] = color.value;
}
const Glyph &glyphOf(const Font &font, char character) {
    const unsigned char ch = static_cast<unsigned char>(character);
    return font.glyphs[ch >= 32 && ch <= 126 ? ch - 32 : '?' - 32];
}
int textWidth(const Font &font, const char *text) {
    int width = 0;
    for (; *text; ++text) width += glyphOf(font, *text).advance;
    return width;
}
// Leaves out what goes over the right end
void drawText(const Font &font, int row, int x, int top, const char *text, Color color, int right = Platform::kWidth) {
    if (row < top || row >= top + font.height) return;
    for (; *text; ++text) {
        const Glyph &glyph = glyphOf(font, *text);
        if (x + glyph.advance > right) return;
        const int gy = row - top - glyph.y;
        if (gy >= 0 && gy < glyph.height) for (int gx = 0; gx < glyph.width; ++gx) {
            const int at = x + glyph.x + gx, index = gy * glyph.width + gx;
            if (at < 0 || at >= Platform::kWidth) continue;
            Color mixed(line[at]);
            mixed.mix(color, (font.pixels[glyph.offset + (index >> 1)] >> ((index & 1) * 4) & 15) * 17);
            line[at] = mixed.value;
        }
        x += glyph.advance;
    }
}
// In the middle between two ends
void centerText(const Font &font, int row, int left, int right, int top, const char *text, Color color) {
    const int space = right - left - textWidth(font, text);
    drawText(font, row, left + (space > 0 ? space / 2 : 0), top, text, color, right);
}
// The same as drawKeyHints of the firmware, for 20 rows
void drawHints(int row, int x, int top, Hints hints) {
    if (row < top || row >= top + 20) return;
    for (const Hint &hint : hints) {
        const int width = textWidth(smallFont, hint.key) + 10;
        roundRect(row, x, top + 3, width, 14, 7, selectedColor);
        drawText(smallFont, row, x + 5, top + 1, hint.key, textColor);
        x += width + 5;
        drawText(smallFont, row, x, top + 1, hint.action, dimColor);
        x += textWidth(smallFont, hint.action) + 14;
    }
}
// A triangle, for the arrows of the keyboard
void drawArrow(int row, int middle, int top, uint8_t scan, Color color) {
    const int y = row - top; // 0 to 6
    if (y < 0 || y > 6) return;
    const int away = y < 3 ? 3 - y : y - 3; // From the middle row
    int from = 0, to = -1;
    if (scan == Input::kUp && y > 0 && y < 6) { from = 1 - y; to = y - 1; }
    if (scan == Input::kDown && y > 0 && y < 6) { from = y - 5; to = 5 - y; }
    if (scan == Input::kLeft) { from = away - 2; to = 1; }
    if (scan == Input::kRight) { from = -1; to = 2 - away; }
    for (int x = from; x <= to; ++x) line[middle + x] = color.value;
}
}

void Platform::command(uint8_t cmd, const uint8_t *data, size_t size) {
    gpio_put(DISPLAY_DC_PIN, 0);
    spi_write_blocking(spi0, &cmd, 1);
    if (size) { gpio_put(DISPLAY_DC_PIN, 1); spi_write_blocking(spi0, data, size); }
}
void Platform::init() {
    const uint8_t pins[] = {KEY_UP_PIN, KEY_DOWN_PIN, KEY_LEFT_PIN, KEY_RIGHT_PIN,
        KEY_A_PIN, KEY_B_PIN, KEY_START_PIN, KEY_SELECT_PIN};
    for (uint8_t pin : pins) { gpio_init(pin); gpio_set_dir(pin, GPIO_IN); gpio_pull_up(pin); }
    for (uint8_t pin : {DISPLAY_DC_PIN, DISPLAY_CS_PIN, DISPLAY_RST_PIN}) {
        gpio_init(pin); gpio_set_dir(pin, GPIO_OUT); gpio_put(pin, 1);
    }
    spi_init(spi0, 110 * 1000 * 1000); // The same as in the firmware
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(DISPLAY_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(DISPLAY_MOSI_PIN, GPIO_FUNC_SPI);
    gpio_put(DISPLAY_RST_PIN, 0); sleep_ms(10);
    gpio_put(DISPLAY_RST_PIN, 1); sleep_ms(120);
    gpio_put(DISPLAY_CS_PIN, 0);
    command(0x11); sleep_ms(120);
    const uint8_t madctl = 0x78, colmod = 0x55;
    command(0x36, &madctl, 1);
    command(0x3a, &colmod, 1);
    const uint8_t porch[] = {0x0c, 0x0c, 0x00, 0x33, 0x33};
    const uint8_t power[] = {0xa4, 0xa1};
    const uint8_t positiveGamma[] = {0xd0,0x01,0x04,0x09,0x0b,0x07,0x2e,0x44,0x43,0x0b,0x16,0x15,0x17,0x1d};
    const uint8_t negativeGamma[] = {0xd0,0x01,0x05,0x0a,0x0b,0x08,0x2f,0x44,0x41,0x0a,0x15,0x14,0x19,0x1d};
    command(0xb2, porch, sizeof(porch));
    const uint8_t gate = 0x75, vcom = 0x2b, lcm = 0x2c, enable = 0x01;
    const uint8_t vrh = 0x0b, vdv = 0x20, rate = 0x0f;
    command(0xb7, &gate, 1); command(0xbb, &vcom, 1); command(0xc0, &lcm, 1);
    command(0xc2, &enable, 1); command(0xc3, &vrh, 1); command(0xc4, &vdv, 1);
    command(0xc6, &rate, 1); command(0xd0, power, sizeof(power));
    command(0xe0, positiveGamma, sizeof(positiveGamma));
    command(0xe1, negativeGamma, sizeof(negativeGamma));
    command(0x29);
    const uint8_t area[4] = {0, 0, 1, 63};
    const uint8_t rows[4] = {0, 0, 0, 239};
    command(0x2a, area, 4);
    command(0x2b, rows, 4);
}
uint8_t Platform::buttons() const {
    const uint8_t pins[] = {KEY_UP_PIN, KEY_DOWN_PIN, KEY_LEFT_PIN, KEY_RIGHT_PIN,
        KEY_A_PIN, KEY_B_PIN, KEY_START_PIN, KEY_SELECT_PIN};
    uint8_t result = 0;
    for (unsigned i = 0; i < 8; ++i) if (!gpio_get(pins[i])) result |= 1u << i;
    return result;
}
void Platform::window(int top, int height) {
    nextLine_ = -1;
    const uint8_t rows[4] = {0, static_cast<uint8_t>(top), 0, static_cast<uint8_t>(top + height - 1)};
    command(0x2b, rows, 4);
    command(0x2c);
    gpio_put(DISPLAY_DC_PIN, 1);
}
void Platform::row(const uint16_t *colors) {
    // LCD expects big endian RGB565 while the RP2040 is little endian.
    for (int x = 0; x < kWidth; ++x) { bytes[x * 2] = colors[x] >> 8; bytes[x * 2 + 1] = colors[x]; }
    spi_write_blocking(spi0, bytes, sizeof(bytes));
}
void Platform::showPage(const char *title, const char *text, const char *detail, Hints hints) {
    window(0, kHeight);
    for (int y = 0; y < kHeight; ++y) {
        fill(backgroundColor.value);
        drawText(normalFont, y, kMargin, 3, title, textColor);
        roundRect(y, 20, 82, kWidth - 40, 80, 10, panelColor);
        centerText(normalFont, y, 30, kWidth - 30, detail ? 98 : 110, text, textColor);
        if (detail) centerText(smallFont, y, 30, kWidth - 30, 126, detail, dimColor);
        drawHints(y, kMargin, kHintsTop, hints);
        row(line);
    }
}
void Platform::showText(int number, const uint16_t *cells, bool isLarge) {
    const int height = isLarge ? kLargeTextHeight : kTextHeight, width = isLarge ? 8 : 4;
    window(number * height, height);
    for (int y = 0; y < height; ++y) {
        uint16_t *pixel = line;
        for (int i = 0; i < kWidth / width; ++i, pixel += width) {
            const uint8_t character = cells[i];
            const uint16_t color = textColors[cells[i] >> 8 & 15].value, back = textColors[cells[i] >> 12 & 7].value;
            if (character >= 0xb0 && character < 0xe0) {
                for (int x = 0; x < width; ++x) pixel[x] = isBoxPixel(character, x, y, width, height) ? color : back;
                continue;
            }
            const uint8_t shown = shownCharacter(character);
            if (!isLarge) {
                const uint32_t bits = y == 0 ? 0 : textFont[shown - 32] >> (7 - y) * 3;
                pixel[0] = bits & 4 ? color : back;
                pixel[1] = bits & 2 ? color : back;
                pixel[2] = bits & 1 ? color : back;
                pixel[3] = back;
                continue;
            }
            for (int x = 0; x < width; ++x) pixel[x] = back;
            const Glyph &glyph = pixelFont.glyphs[shown - 32];
            const int row = y - 1 - glyph.y;
            if (row >= 0 && row < glyph.height) for (int x = 0; x < glyph.width; ++x) {
                const int index = row * glyph.width + x, to = x + glyph.x;
                if (to >= 0 && to < width && (pixelFont.pixels[glyph.offset + (index >> 1)] >> ((index & 1) * 4) & 15) > 7) pixel[to] = color;
            }
        }
        row(line);
    }
}
void Platform::showKeyboard(const Input &input) {
    constexpr int kUnit = 11, kLeftEnd = (kWidth - Input::kRowWidth * kUnit) / 2 + 1, kRowHeight = 19, kFirst = kKeyboardTop + 4;
    const Key &selected = input.selected();
    window(kKeyboardTop, kHeight - kKeyboardTop);
    for (int y = kKeyboardTop; y < kHeight; ++y) {
        fill(backgroundColor.value);
        const int number = (y - kFirst) / kRowHeight, top = kFirst + number * kRowHeight;
        if (y >= kFirst && number < Input::kRows) {
            const Key *key;
            int x = kLeftEnd;
            for (int left = input.keys(number, key); left > 0; --left, ++key) {
                const int width = key->width * kUnit - 2;
                const bool isSelected = key == &selected, isActive = input.isActive(*key);
                const bool isLetter = key->width == 2 && key->label[1] == 0;
                roundRect(y, x, top, width, kRowHeight - 2, 4, isSelected ? highlightColor : isActive ? dimColor : isLetter ? selectedColor : panelColor);
                const Color color = isSelected || isActive ? inkColor : textColor;
                if (key->scan == Input::kUp || key->scan == Input::kDown || key->scan == Input::kLeft || key->scan == Input::kRight)
                    drawArrow(y, x + width / 2, top + 5, key->scan, color);
                else centerText(smallFont, y, x, x + width, top - 1, input.shift() ? key->shifted : key->label, color);
                x += key->width * kUnit;
            }
        }
        drawHints(y, kMargin, kHintsTop, {{"B", "Delete"}, {"Start", "Enter"}, {"Select", input.hasMouse() ? "Mouse" : "Hide"}});
        row(line);
    }
}
void Platform::showLine(int line, const uint16_t *colors) {
    if (line != nextLine_) window(line, kHeight - line);
    row(colors);
    nextLine_ = line + 1;
}
void Platform::showHints(Hints hints) {
    window(kHintsTop, kHeight - kHintsTop);
    for (int y = kHintsTop; y < kHeight; ++y) {
        fill(backgroundColor.value);
        drawHints(y, kMargin, kHintsTop, hints);
        row(line);
    }
}
void Platform::showStatus(Hints upper, Hints lower) {
    window(kStatusTop, kHeight - kStatusTop);
    for (int y = kStatusTop; y < kHeight; ++y) {
        fill(backgroundColor.value);
        drawHints(y, kMargin, kStatusTop + 1, upper);
        drawHints(y, kMargin, kHintsTop, lower);
        row(line);
    }
}
[[noreturn]] void Platform::returnToFirmware() {
    watchdog_hw->scratch[0] = APP_NOTE_RETURNED;
    watchdog_hw->scratch[1] = 0;
    watchdog_reboot(0, 0, 0);
    while (true) tight_loop_contents();
}
}
