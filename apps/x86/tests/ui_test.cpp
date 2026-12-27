// Draws the keyboard and the pages on a simulated display, and checks that everything fits.
// Usage: ui_test [folder for screenshots]
#include "../src/platform.cpp"
#include "../src/input.cpp"
#include <cstdio>
#include <string>
#include "check.h"

using namespace x86;
static uint16_t pixels[Platform::kHeight][Platform::kWidth];
static uint8_t currentCommand, parameters[4];
static size_t position;
static int firstLine, lastLine;

void spi_write_blocking(int, const uint8_t *data, size_t size) {
    if (!pinLevels[DISPLAY_DC_PIN]) { currentCommand = *data; position = 0; return; }
    for (size_t i = 0; i < size; ++i, ++position) {
        if (currentCommand == 0x2b && position < 4) {
            parameters[position] = data[i];
            if (position == 3) { firstLine = parameters[1]; lastLine = parameters[3]; }
        } else if (currentCommand == 0x2c) {
            const int y = firstLine + position / 2 / Platform::kWidth, x = position / 2 % Platform::kWidth;
            CHECK(y <= lastLine && lastLine < Platform::kHeight);
            pixels[y][x] = position % 2 ? pixels[y][x] | data[i] : data[i] << 8;
        }
    }
}

static std::string folder;
static Platform platform;
struct Sink : GuestInputSink {
    void key(uint8_t, bool) override {}
    void mouse(int8_t, int8_t, uint8_t) override {}
} sink;

static void save(const char *name) {
    if (folder.empty()) return;
    FILE *file = std::fopen((folder + "/pc-" + name + ".ppm").c_str(), "wb");
    CHECK(file);
    std::fprintf(file, "P6 320 240 255\n");
    for (auto &row : pixels) for (uint16_t pixel : row) {
        const uint8_t parts[] = {uint8_t((pixel & 31) << 3), uint8_t((pixel >> 5 & 63) << 2), uint8_t((pixel >> 11) << 3)};
        std::fwrite(parts, 1, 3, file);
    }
    std::fclose(file);
}
static void drawDos(bool isLarge) {
    const char *lines[] = {"FreeDOS kernel 2043 (build 2043 OEM:0xfd)", "", "C:\\>dir /w", " Volume in drive C is TIGER", "",
        "\xda\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc2\xc4\xc4\xc4\xc4\xc4\xbf \xc9\xcd\xcd\xcd\xcd\xcb\xcd\xcd\xbb", "\xb3 Files \xb3 41  \xb3 \xba\xb0\xb1\xb2\xdb\xba\xdc\xdf\xba",
        "\xc3\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc5\xc4\xc4\xc4\xc4\xc4\xb4 \xcc\xcd\xcd\xcd\xcd\xce\xcd\xcd\xb9", "\xb3 Free  \xb3 2 MB\xb3 \xba\xdd\xde  \xba\x18\x19\xba",
        "\xc0\xc4\xc4\xc4\xc4\xc4\xc4\xc4\xc1\xc4\xc4\xc4\xc4\xc4\xd9 \xc8\xcd\xcd\xcd\xcd\xca\xcd\xcd\xbc", "", "C:\\>type readme.txt"};
    for (int i = 0; i < (isLarge ? 12 : 25); ++i) {
        uint16_t cells[80];
        for (auto &cell : cells) cell = 0x0720;
        for (int x = 0; i < 12 && lines[i][x]; ++x) cells[x] = (i >= 5 && i <= 9 ? 0x1f00 : 0x0700) | uint8_t(lines[i][x]);
        platform.showText(i, cells, isLarge);
    }
}

// Every label fits on its key.
static void checkLabels(const Input &input) {
    for (int row = 0; row < Input::kRows; ++row) {
        const Key *keys;
        for (int i = input.keys(row, keys) - 1; i >= 0; --i) {
            const bool isArrow = keys[i].scan == Input::kUp || keys[i].scan == Input::kDown || keys[i].scan == Input::kLeft || keys[i].scan == Input::kRight;
            for (const char *label : {keys[i].label, keys[i].shifted}) if (!isArrow && textWidth(smallFont, label) > keys[i].width * 11 - 2) {
                std::fprintf(stderr, "%s has %d pixels\n", label, textWidth(smallFont, label));
                CHECK(false);
            }
        }
    }
}
static void press(Input &input, std::initializer_list<uint8_t> buttons) {
    for (uint8_t button : buttons) { input.update(button, 0, sink); input.update(0, 0, sink); }
}
int hintsWidth(Hints hints) {
    int width = -14;
    for (const Hint &hint : hints) width += textWidth(smallFont, hint.key) + 15 + textWidth(smallFont, hint.action) + 14;
    return width;
}
// The last hint has to end before the edge
static void checkHints(Hints hints) {
    const int end = 12 + hintsWidth(hints);
    if (end > Platform::kWidth - 4) std::fprintf(stderr, "%s to %s end at %d\n", hints.begin()->action, (hints.end() - 1)->action, end);
    CHECK(end <= Platform::kWidth - 4);
}

int main(int argc, char **argv) {
    if (argc > 1) folder = argv[1];
    platform.init();
    Input input;
    drawDos(true);
    platform.showKeyboard(input);
    save("keyboard");
    checkLabels(input);
    press(input, {Down, Left, Left, Left, Left, Left, A}); // Shift
    CHECK(input.shift());
    press(input, {Up});
    input.setMouse(true, sink);
    platform.showKeyboard(input);
    save("shift");
    press(input, {Down, A, Down, A, Up, Up, Up, Right});
    platform.showKeyboard(input);
    checkLabels(input);
    save("functions");

    drawDos(false);
    platform.showStatus({{"A", "Enter"}, {"B", "Delete"}, {"Start", "Space"}}, {{"Select", "Keyboard"}, {"Hold Select", "Leave"}});
    save("text");
    platform.showStatus({{"Arrows", "Move"}, {"A", "Left click"}, {"B", "Right click"}}, {{"Select", "Arrow keys"}, {"Hold Select", "Leave"}});
    save("mouse");
    platform.showPage("386 Emulator", "ELKS.img", "Starting", {});
    save("start");
    platform.showPage("386 Emulator", "Go on from here next time?", "Otherwise the PC starts again", {{"A", "Yes"}, {"B", "No"}, {"Start", "Back to the PC"}});
    save("leave");
    platform.showPage("386 Emulator", "Cannot write to the SD card", nullptr, {{"B", "Back"}});
    save("problem");
    for (int y = 0; y < 220; ++y) { uint16_t colors[320]; for (int x = 0; x < 320; ++x) colors[x] = x * 8 ^ y; platform.showLine(y, colors); }
    platform.showHints({{"Start", "Zoom"}, {"Select", "Keys"}, {"Hold Select", "Leave"}});
    save("picture");
    checkHints({{"Arrows", "Move"}, {"A", "Left click"}, {"B", "Right click"}});
    checkHints({{"B", "Delete"}, {"Start", "Enter"}, {"Select", "Mouse"}});
    checkHints({{"Start", "Zoom"}, {"Select", "Keys"}, {"Hold Select", "Leave"}});
    checkHints({{"A", "Yes"}, {"B", "No"}, {"Start", "Back to the PC"}});
    std::puts("Screens of the PC passed");
}
