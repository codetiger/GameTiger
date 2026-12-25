// Runs games in Python on a computer, from a simulated card. Includes the source files
// it needs, as romlist_test.cpp does.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

// The test looks at the inside of the screens
#define private public
#define protected public
#include "../src/engine/assets.cpp"
#include "../src/engine/cardsave.cpp"
#include "../src/engine/effects.cpp"
#include "../src/engine/font.cpp"
#include "../src/engine/framebuffer.cpp"
#include "../src/engine/game.cpp"
#include "../src/engine/gamesave.cpp"
#undef HEADER_MAGIC
#undef CHECKSUM_START
#include "../src/engine/image.cpp"
#undef HEADER_MAGIC
#include "../src/engine/romstore.cpp"
#include "../src/engine/sound.cpp"
#include "../src/engine/text.cpp"
#include "../src/engine/theme.cpp"
// With the memory of the simulator, as the pointers of a computer are larger
#define SIMULATOR
#include "../src/screens/pythongames.cpp"
#include "../src/screens/pythonscreen.cpp"
#include "../src/screens/romlistscreen.cpp"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\nPython: line %d, %s\n", __FILE__, __LINE__, #condition, pyErrorLine, pyError != NULL ? pyError : ""); exit(1); } } while(0)

#include "gameflash.h"
#include "simcard.h"
#include "testsettings.h"
#include "testregistry.h"
#include "stages.h"

// Replaces engine/common.cpp and drivers/keyboard.cpp. The time goes on with every
// question, so that endless scripts get stopped.
static uint32_t now;
static bool selectDown;
timetype getTime() { return now; }
uint16_t getTimeDiffMS(timetype start) { return ++now - start; }
static size_t freeMemory = 130 * 1024;
size_t getFreeMemory() { return freeMemory; }
bool isKeyDown(uint8_t key) { return key == KEY_SELECT && selectDown; }

static Display display;
static bool left;
static std::string folder;

static void onReturn(int8_t menu, uint8_t option) {
    CHECK(menu == PYTHONSCREEN);
    left = true;
}

static void show(Screen &screen, const char *name) {
    screen.draw(&display);
    if(!folder.empty())
        display.save((folder + "/python-" + name + ".ppm").c_str());
}

static void formatCard() {
    static uint8_t work[4096];
    MKFS_PARM format = {FM_FAT | FM_FAT32, 0, 0, 0, 0};
    card.insert(CARD_LARGE, 64 * 2048);
    CHECK(openStorage() == STORAGE_UNKNOWN_FORMAT);
    CHECK(f_mkfs("", &format, work, sizeof(work)) == FR_OK && openStorage() == STORAGE_READY);
    CHECK(f_mkdir("/python") == FR_OK);
}

static void writeFile(const char *path, const std::string &data) {
    FIL file;
    UINT size;
    CHECK(f_open(&file, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
    CHECK(f_write(&file, data.data(), data.size(), &size) == FR_OK && size == data.size() && f_close(&file) == FR_OK);
}

static std::string readLocal(const std::string &path) {
    FILE *file = fopen(path.c_str(), "rb");
    CHECK(file != NULL);
    std::string text(500000, 0);
    text.resize(fread(&text[0], 1, text.size(), file));
    fclose(file);
    return text;
}

// Adds the pictures of a game to its script, as in the firmware and on the card
static std::string addPictures(std::string script, const std::string &pictures) {
    script.resize((script.size() + 4) & ~3);
    return script + pictures;
}

// A running script. A copy with the exact size finds access outside of it.
struct Script {
    std::vector<uint8_t> source;
    PythonScreen screen;

    Script(const std::string &text, const char *savePath = "/saves/Test.py.sav", int level = 1)
        : source(text.begin(), text.end()), screen(onReturn, NULL, level, source.data(), source.size(), savePath) { left = false; }
    void press(uint8_t key) {
        this->screen.keyPressed(key);
        this->screen.keyReleased(key);
    }
    void run(int frames) {
        for (int i = 0; i < frames; i++) {
            this->screen.update(17);
            this->screen.draw(&display);
        }
    }
};

#define GAME "from gametiger import *\nclass Test(Game):\n"
#define START "    def on_start(self): pass\n"
#define DRAW "    def on_draw(self, screen): pass\n"
#define RUN "run(Test)\n"

static uint16_t pixel(int x, int y) { return display.getRow(y)[x].value; }

static void testErrors() {
    static const struct { const char *name, *source; int line; const char *text; } tests[] = {
        {"syntax", "x = 1\ny = = 2\n", 2, "invalid syntax"},
        {"name", GAME START "    def on_draw(self, screen):\n        screen.clear(colour)\n" RUN, 5, "NameError: name 'colour' isn't defined"},
        {"no run", GAME START DRAW, 0, "has to end with run"},
        {"instance", GAME START DRAW "run(Test())\n", 5, "without brackets"},
        {"no draw", GAME START RUN, 0, "no attribute 'on_draw'"},
        {"memory", "a = []\nwhile True:\n    a.append(bytearray(1000))\n", 3, "MemoryError"},
        {"recursion", "def f():\n    f()\nf()\n", 2, "recursion"},
        {"import", "import nothing\n", 1, "ImportError"},
        {"arguments", GAME START "    def on_draw(self, screen):\n        screen.fill_rect(1, 2)\n" RUN, 5, "TypeError"},
        {"color", "from gametiger import *\nImage(('ab',), {'a': 1})\n", 2, "no color for b"},
        {"rows", "from gametiger import *\nImage(('aa', 'a'), {'a': 1})\n", 2, "Row 2 of the image has 1 letters, not 2"},
        {"no image", "from gametiger import *\nImage((), {})\n", 2, "1 to 320 columns"},
        {"tick", GAME START DRAW "    def on_tick(self): 1 // 0\n    def on_update(self, ms): self.set_tick_time(5)\n" RUN, 5, "ZeroDivisionError"},
        {"high score", GAME "    def on_start(self): self.high_score = 1\n" DRAW RUN, 3, "AttributeError"},
        {"sound", "from gametiger import *\nplay_sound(11)\n", 2, "no such sound"},
        {"random", "from gametiger import *\nrandom_int(0)\n", 2, "above 0"},
        {"tile", GAME START "    def on_draw(self, screen): screen.tiles((None,), b'\\0\\1', 2)\n" RUN, 4, "no image for cell 1"},
        {"tiles", GAME START "    def on_draw(self, screen):\n        screen.tiles((Image(('a',), {'a': 1}), Image(('aa',), {'a': 1})), b'', 2)\n" RUN, 5, "same size"},
        {"no tile", GAME START "    def on_draw(self, screen): screen.tiles((1,), b'', 2)\n" RUN, 4, "needs an Image"},
        {"place", GAME START "    def on_draw(self, screen): screen.images(Image(('a',), {'a': 1}), [(1,)])\n" RUN, 4, "needs x and y"},
        {"draw later", GAME START "    def on_draw(self, screen): self.screen = screen\n    def on_key(self, key): self.screen.clear(0)\n" RUN, 5, "only in on_draw"},
        {"font", GAME START "    def on_draw(self, screen): screen.text('a', 1, 2, font=4)\n" RUN, 4, "font is SMALL"},
        {"text color", GAME START "    def on_draw(self, screen): screen.text('a', 1, 2, 1, LARGE, 0)\n" RUN, 4, "Write font="},
        {"centered", GAME START "    def on_draw(self, screen): screen.text_center('a', 1, 2, LARGE)\n" RUN, 4, "extra positional"},
        {"text name", GAME START "    def on_draw(self, screen): screen.text('a', 1, 2, size=2)\n" RUN, 4, "extra keyword"},
        {"text scale", GAME START "    def on_draw(self, screen): screen.text('a', 1, 2, scale=9)\n" RUN, 4, "1 to 8"},
        {"text of error", "class E(Exception):\n    def __str__(self): return 1 // 0\nraise E()\n", 3, ""},
        {"save type", GAME "    def on_start(self): self.save_data({'a': [1, self]})\n" DRAW RUN, 3, "Cannot save a Test"},
        {"save depth", GAME "    def on_start(self):\n        a = []\n        a.append(a)\n        self.save_data(a)\n" DRAW RUN, 6, "too many lists"},
        {"save size", GAME "    def on_start(self): self.save_data('a' * 2046)\n" DRAW RUN, 3, "too large: 2048 of 2047"},
        {"save number", GAME "    def on_start(self): self.save_data(float('inf'))\n" DRAW RUN, 3, "cannot be saved"},
        {"level", GAME "    def on_start(self): self.level = 2\n" DRAW RUN, 3, "AttributeError"},
        {"burst", GAME "    def on_start(self): self.burst(1, 2)\n" DRAW RUN, 3, "TypeError"},
        {"no pictures", "from gametiger import *\nSheet('a')\n", 2, "no pictures"},
        {"sheet", GAME START "    def on_draw(self, screen): screen.sprite(1, 0, 0, 0)\n" RUN, 4, "needs a Sheet"},
        {"body", "from gametiger import *\nBody(1, 2, 0, 5)\n", 2, "width and height"},
        {"body name", "from gametiger import *\nBody(1, 2, 5, 5).speed = 1\n", 2, "AttributeError"},
        {"body size", "from gametiger import *\nBody(1, 2, 5, 5).width = 1\n", 2, "AttributeError"},
        {"world", "from gametiger import *\nWorld([1, 2], 2)\n", 2, "have to be a bytearray"},
        {"columns", "from gametiger import *\nWorld(b'ab', 0)\n", 2, "at least one column"},
        {"move", "from gametiger import *\nWorld(b'ab', 2).move(1, 17)\n", 2, "needs a Body"},
        {"exit", "raise SystemExit\n", 1, "SystemExit"},
    };
    for (const auto &test : tests) {
        Script script(test.source);
        script.run(3);
        if(script.screen.state == PythonScreen::PLAYING)
            script.press(KEY_A);
        script.run(1);
        if(script.screen.state != PythonScreen::FAILED || pyErrorLine != test.line || strstr(pyError, test.text) == NULL)
            fprintf(stderr, "Script: %s\n", test.name);
        CHECK(script.screen.state == PythonScreen::FAILED);
        CHECK(pyErrorLine == test.line && strstr(pyError, test.text) != NULL);
        CHECK(script.screen.memory == NULL && current == NULL && script.screen.finishSave() && !left);
        show(script.screen, (std::string("error-") + test.name).c_str());
        script.press(KEY_A);
        CHECK(left);
    }
    freeMemory = 20 * 1024;
    {
        Script script(GAME START DRAW RUN);
        CHECK(script.screen.state == PythonScreen::FAILED && strcmp(pyError, "Not enough memory") == 0);
    }
    freeMemory = 130 * 1024;
}

// Scripts that never return can be stopped, wherever they are
static void testStop() {
    const std::string loop = "        while True: pass\n";
    const std::string scripts[] = {
        "while True: pass\n",
        GAME "    def on_start(self):\n" + loop + DRAW RUN,
        GAME START "    def on_draw(self, screen):\n" + loop + RUN,
        GAME START DRAW "    def on_update(self, ms):\n" + loop + RUN,
        GAME START DRAW "    def on_key(self, key):\n" + loop + RUN,
        GAME START DRAW "    def on_update(self, ms):\n        while True:\n            try: 1 // 0\n            except Exception: pass\n" RUN,
    };
    for (const std::string &text : scripts) {
        selectDown = true;
        Script script(text);
        script.run(2);
        if(script.screen.state == PythonScreen::PLAYING)
            script.press(KEY_A);
        CHECK(script.screen.state == PythonScreen::STOPPED && !left);
        // Only leaves after the key is released, and does not pass it on
        script.press(KEY_SELECT);
        script.run(5);
        CHECK(!left);
        selectDown = false;
        script.run(1);
        CHECK(left);
    }
}

// Long scripts are read in parts. They have to work and count their lines as before,
// wherever these parts end.
static void testParts() {
    const std::string blocks[] = {
        "a = '''\nx = 1\ndef \\''' \"\n'''\nassert len(a) == 17, len(a)\n",
        "b = [1,\n2, # )\n']', \"\\\"[\", '''('''\n]\nassert b[2:] == [']', '\"[', '(']\n",
        "if total < 0:\n    pass\nelif total:\n    n = 1\nelse:\n    n = 0\nassert n == (total > 0)\n",
        "try:\n    1 // 0\n# a comment ('\nexcept ZeroDivisionError:\n    c = 1\nfinally:\n    c += 1\nassert c == 2\n",
        "for i in range(2):\n    d = i\nelse:\n    d = 7\n\nassert d == 7\n",
        "e = 1 + \\\n2\nassert e == 3\n",
        "@double\n# between\n@double\ndef f(): return 5\nassert f() == 20\n",
        "class G:\n    '''A \"text\"\nat the start of a line'''\n    x = {\n'a': 1,\n    }\nassert G.x['a'] == 1\r\n",
        "elsewhere = 1; excepted = r'\\''; h = f'{elsewhere}('\nassert h == '1('\n",
        "\n\t\n   # )\n#(\n",
    };
    for (int round = 0; round < 60; round++) {
        std::string text = "total = 0\ndef double(f): return lambda: 2 * f()\n";
        const int count = 20 + rand() % 60;
        for (int i = 0; i < count; i++)
            text += blocks[rand() % 10] + (rand() % 3 ? "total += 1\n" : "total += 1 # " + std::string(rand() % 700, 'x') + "\n");
        const int lines = std::count(text.begin(), text.end(), '\n');
        {
            Script script(text + "assert total == " + std::to_string(count) + "\n" GAME START DRAW RUN);
            CHECK(script.screen.state == PythonScreen::PLAYING);
        }
        // An error in a later part has the right line, also without a line end behind it
        const bool isSyntax = round % 2 == 0;
        Script script(text + (isSyntax ? "x = = 1" : "1 // 0"));
        CHECK(script.screen.state == PythonScreen::FAILED && pyErrorLine == lines + 1);
        CHECK(strstr(pyError, isSyntax ? "invalid syntax" : "ZeroDivision") != NULL);
    }
    // Texts and brackets that do not end
    for (const char *end : {"x = '''\n", "x = (\n", "x = 'a\n", "x = 1 \\", "x = '\\", "x = )\n", "x = '''a\\"}) {
        Script script(std::string(3000, '\n') + "y = 1\n" + end);
        CHECK(script.screen.state == PythonScreen::FAILED && pyErrorLine >= 3000);
    }
    // More than fits at once
    std::string large;
    while(large.size() < 200000)
        large += "def f(a, b):\n    if a > b: return [a + 1, b * 2, 'text']\n    return (a, b, a - b)\n";
    Script script(large + GAME START DRAW RUN);
    CHECK(script.screen.state == PythonScreen::PLAYING);
}

static void testDrawing() {
    Script script(GAME
        "    def on_start(self):\n"
        "        self.a = Image(('r.', ' b'), {'r': 0xFF0000, 'b': 0x0000FF})\n"
        "        self.d = Image(['dd'] * 2, {'d': 0x000400})\n"
        "    def on_draw(self, s):\n"
        "        s.clear(0xFFFFFF)\n"
        "        s.image(self.a, 10, 20)\n"
        "        s.image(self.a, -1, -1)\n"
        "        s.image(self.a, 319, 239)\n"
        "        s.image(self.a, 1e9, -5000000000)\n"
        "        s.image(self.d, 50.9, 60.9)\n"
        "        s.images(self.a, [(1, 2), [3.5, 4, 'x']], 100, 100, 10)\n"
        "        s.tiles((None, self.a, self.d), bytearray((0, 1, 2, 1)), 2, 200, 100)\n"
        "        s.tiles((None, self.a), [1, 0, 0, 1], 3, 220, 100)\n"
        "        s.fill_rect(-5, 200, 10, 5, 0x00FF00)\n"
        "        s.fill_rect(0, 0, -10, 5, 0)\n"
        "        s.pixel(300, 5, 0xFF0000)\n"
        "        s.rect(300, 10, 5, 5, 0xFF0000)\n"
        "        s.text(12.5, 10, 150)\n"
        "        s.text_right(f'{self.a.width}', 300, 150, 2)\n"
        "        s.text_center(None, 180)\n" RUN);
    script.run(2);
    CHECK(script.screen.state == PythonScreen::PLAYING);
    const uint16_t red = Color(255, 0, 0).value, blue = Color(0, 0, 255).value, white = 0xffff, green = Color(0, 255, 0).value;
    CHECK(pixel(10, 20) == red && pixel(11, 20) == white && pixel(10, 21) == white && pixel(11, 21) == blue);
    CHECK(pixel(0, 0) == blue && pixel(319, 239) == red);
    // Almost black, but not transparent
    CHECK(pixel(50, 60) == 0 && pixel(51, 61) == 0 && pixel(52, 61) == white);
    CHECK(pixel(110, 120) == red && pixel(111, 121) == blue && pixel(130, 140) == red);
    CHECK(pixel(200, 100) == white && pixel(202, 100) == red && pixel(200, 102) == 0 && pixel(203, 103) == blue);
    CHECK(pixel(220, 100) == red && pixel(222, 100) == white && pixel(220, 102) == red);
    CHECK(pixel(0, 200) == green && pixel(4, 204) == green && pixel(5, 200) == white);
    CHECK(pixel(300, 5) == red && pixel(300, 10) == red && pixel(301, 11) == white && pixel(304, 14) == red);
    show(script.screen, "drawing");
}

// Bodies in a small world, with cells of 10 pixels
static void testWorld() {
    Script script(GAME
        "    def on_start(self): pass\n"
        "    def on_draw(self, s): pass\n"
        "cells = bytearray((0, 0, 0, 0, 0, 0,\n"
        "                   0, 0, 0, 0, 0, 0,\n"
        "                   0, 0, 2, 2, 0, 3,\n"
        "                   0, 0, 0, 0, 0, 1,\n"
        "                   1, 1, 1, 1, 0, 1))\n"
        "world = World(cells, 6, 10, (2,), (3,))\n"
        "def fall(x, y, vx=0, vy=0, times=60):\n"
        "    b = Body(x, y, 8, 8)\n"
        "    b.gravity = 500\n"
        "    b.vx = vx\n"
        "    b.vy = vy\n"
        "    for i in range(times): world.move(b, 17)\n"
        "    return b\n"
        "b = fall(1, 0)\n"
        "assert b.y == 32 and b.on_ground and b.vy == 0 and not b.on_ceiling and b.on_wall == 0\n"
        "b = fall(21, 0)\n"
        "assert b.y == 12 and b.on_ground\n" // On the platform
        "b.drop = True\n"
        "world.move(b, 17)\n"
        "assert not b.on_ground\n"
        "for i in range(60): world.move(b, 17)\n"
        "assert b.y == 32\n"
        "b.drop = False\n"
        "b.vy = -220\n" // Through the platform from below, and onto it
        "for i in range(60): world.move(b, 17)\n"
        "assert b.y == 12 and b.on_ground\n"
        "b = fall(51, 0)\n"
        "assert b.y == 22\n" // Through the passable cell
        "b = fall(1, 30, 60)\n"
        "assert b.x > 38 and b.y > 40\n" // Into the hole
        "b = Body(1, 32, 8, 8)\n"
        "for vx, x, side in (5000, 42, 1), (-5000, 0, -1), (60, 2.02, 0):\n"
        "    b.x = 1\n"
        "    b.vx = vx\n"
        "    world.move(b, 17)\n"
        "    assert abs(b.x - x) < 0.01 and b.on_wall == side and (b.vx == 0) == bool(side)\n"
        "b.vx = float('nan')\n"
        "b.vy = 1e30\n"
        "world.move(b, 17)\n"
        "b.x = -1e30\n"
        "b.vx = b.vy = 10\n"
        "world.move(b, 100000)\n"
        "cells[1] = 1\n" // A ceiling
        "b = fall(11, 32, 0, -400, 6)\n"
        "assert b.vy >= 0 and b.y >= 10\n"
        "assert world.is_solid(25, 25) and world.is_solid(5, 45) and not world.is_solid(55, 25)\n"
        "assert not world.is_solid(5, -5) and not world.is_solid(5, 55) and world.is_solid(-1, 5)\n"
        "a = Body(0, 0, 10, 10)\n"
        "assert a.touches(Body(9, 9, 5, 5)) and not a.touches(Body(10, 0, 5, 5)) and a.width == 10\n"
        // Jumps are equally high at all frame rates
        "heights = []\n"
        "for ms in 5, 17, 40:\n"
        "    b = Body(1, 0, 8, 8)\n"
        "    b.gravity = 500\n"
        "    b.vy = -200\n"
        "    top = 0\n"
        "    while b.vy < 0:\n"
        "        world.move(b, ms)\n"
        "        top = min(top, b.y)\n"
        "    heights.append(top)\n"
        "assert max(heights) - min(heights) < 1\n" RUN);
    CHECK(script.screen.state == PythonScreen::PLAYING);
}

// Leftmost and rightmost column with a color, or 320 and -1
static std::pair<int, int> findColumns(uint16_t color, int top, int bottom) {
    std::pair<int, int> found(DISPLAY_WIDTH, -1);
    for (int y = top; y < bottom; y++)
        for (int x = 0; x < DISPLAY_WIDTH; x++)
            if(pixel(x, y) == color)
                found = {std::min(found.first, x), std::max(found.second, x)};
    return found;
}

static void testText() {
    Script script(GAME
        "    def on_start(self):\n"
        "        self.score = text_width('Tiger', LARGE)\n"
        "        if text_width('Tiger', LARGE, 2) != 2 * self.score or text_width(12) != text_width('12', None): 1 // 0\n"
        "    def on_draw(self, s):\n"
        "        s.clear(0)\n"
        "        s.text('HTigerH', 20, 0, font=LARGE, color=0xFF0000)\n"
        "        s.text_right('H\u00e9H', 300, 50, font=NORMAL, color=0x00FF00)\n"
        "        s.text_center('HTigerH', 80, color=0x0000FF)\n"
        "        s.text_center('H4H', 110, scale=3, font=PIXEL, color=0xFF0000)\n"
        "        s.text_center('HTigerH', 140, 2, font=SMALL)\n"
        "        s.text('white', 20, 190)\n" RUN);
    script.run(2);
    CHECK(script.screen.state == PythonScreen::PLAYING);
    CHECK(script.screen.game->score() == (uint32_t)getTextWidth(largeFont, "Tiger"));
    const uint16_t red = Color(255, 0, 0).value, blue = Color(0, 0, 255).value, green = Color(0, 255, 0).value;
    auto isNear = [](int a, int b) { return abs(a - b) <= 4; };
    auto columns = findColumns(red, 0, 40);
    CHECK(isNear(columns.first, 20) && isNear(columns.second, 20 + getTextWidth(largeFont, "HTigerH")));
    columns = findColumns(green, 50, 80);
    CHECK(isNear(columns.second, 300) && isNear(columns.first, 300 - getTextWidth(normalFont, "H\u00e9H")));
    columns = findColumns(blue, 80, 110);
    CHECK(isNear(columns.first + columns.second, 320) && isNear(columns.second - columns.first, getTextWidth(normalFont, "HTigerH")));
    columns = findColumns(red, 110, 134);
    CHECK(isNear(columns.first, 160 - 36) && isNear(columns.second, 160 + 36));
    CHECK(findColumns(0xffff, 140, 180).second > 0);
    show(script.screen, "text");
}

static void testRules() {
    formatCard();
    // A mark at the start and the line ends of Windows, and no line end at the end
    std::string text = "\xef\xbb\xbf" GAME
        "    def __init__(self): self.keys = 0\n"
        "    def on_start(self):\n"
        "        self.set_key_repeat(100, 50)\n"
        "        self.set_music('A:d=4,o=5,b=200:' + 'c,e,' * 20, 'B:d=4,o=3,b=200:' + 'c,g,' * 20)\n"
        "    def on_draw(self, screen): screen.clear(0)\n"
        "    def on_key(self, key):\n"
        "        self.keys += 1\n"
        "        if key == KEY_UP: self.score += 5\n"
        "        if key == KEY_DOWN: self.game_over('The end ' * 20)\n"
        "        if key == KEY_LEFT: self.game_won()\n"
        "        if key == KEY_RIGHT: self.score = -3\n"
        "        if key == KEY_A: self.pause()\n"
        "        if key == KEY_B: self.set_music('C:d=4,o=6,b=90:' + 'a,b,' * 30)\n"
        "    def on_key_held(self, key): self.score += self.is_held(key)\n"
        "    def on_key_released(self, key): self.score += self.keys\n"
        "run(Test)";
    for (size_t i = 0; (i = text.find('\n', i)) != std::string::npos; i += 2)
        text.insert(i, "\r");
    std::vector<int16_t> samples(400);
    {
        Script script(text);
        PythonGame *game = script.screen.game;
        CHECK(game != NULL && game->isPlaying());
        script.press(KEY_UP);
        CHECK(game->score() == 6); // One for the released key
        script.screen.keyPressed(KEY_UP);
        for (int i = 0; i < 12; i++)
            script.screen.keyDown(KEY_UP);
        CHECK(game->score() > 11);
        script.press(KEY_RIGHT);
        CHECK(game->score() > 0 && game->score() < 11);
        script.press(KEY_UP);
        // Replaces the music while it plays. The old texts must stay in memory
        for (int i = 0; i < 5; i++) {
            script.press(KEY_B);
            script.run(3);
            for (int j = 0; j < 200; j++)
                mixSound(samples.data(), samples.size());
        }
        const uint32_t best = game->highScore();
        script.press(KEY_A);
        CHECK(!game->isPlaying());
        script.run(1); // Saves the score
        uint8_t saved[4];
        CHECK(loadCardSave("/saves/Test.py.sav", saved, 4, NULL) == CARD_SAVE_LOADED && saved[0] == best);
        script.press(KEY_A);
        script.press(KEY_DOWN);
        CHECK(strcmp(game->endText, "The end The end The end The end") == 0);
        script.run(60);
        show(script.screen, "over");
        script.press(KEY_A);
        CHECK(game->isPlaying() && game->score() == 0);
        script.press(KEY_LEFT);
        script.press(KEY_SELECT);
        CHECK(left && script.screen.finishSave());
    }
    {
        Script script(text);
        CHECK(script.screen.game->highScore() > 10);
        // The card is out, and comes back before the end
        for (int i = 0; i < 100; i++)
            script.press(KEY_UP);
        card.type = CARD_NONE;
        script.press(KEY_A);
        script.run(1);
        CHECK(!script.screen.finishSave());
        card.type = CARD_LARGE;
        card.idle = true;
        CHECK(script.screen.finishSave());
    }
    CHECK(Script(text).screen.game->highScore() > 500);
    // Another game has its own score
    CHECK(Script(text, "/saves/Other.py.sav").screen.game->highScore() == 0);
}

static void testLines() {
    Script script(GAME START
        "    def on_draw(self, screen):\n"
        "        screen.clear(0)\n"
        "        screen.line(20, 20.5, 60, 20.5, 5, 0x0000FF)\n"
        "        screen.line(100, 20, 140, 60, 6, 0x0000FF)\n"
        "        screen.line(30, 60, 30, 60, 10, 0x0000FF)\n"
        "        screen.ring(60, 120, 20, 6, 0x0000FF)\n"
        "        screen.ring(160, 120, 20, 6, 0x0000FF, 0.25)\n"
        "        screen.ring(260, 120, 20, 6, 0x0000FF, 0.75)\n"
        "        screen.ring(60, 200, 20, 6, 0x0000FF, 0)\n"
        "        screen.line(100, 200, 140, 200, 0, 0x0000FF)\n"
        "        screen.ring(160, 200, 20, -5, 0x0000FF)\n"
        "        for x in (-1e9, 1e9, float('nan'), float('inf')):\n"
        "            screen.line(x, 230, x, 1e9, 3, 0x0000FF)\n"
        "            screen.ring(x, x, 10, 3, 0x0000FF, x)\n"
        "        screen.ring(160, 120, 1e9, 3, 0x0000FF)\n" RUN);
    const uint16_t blue = Color(0, 0, 255).value;
    script.run(1);
    CHECK(pixel(40, 20) == blue && pixel(40, 18) == blue && pixel(40, 22) == blue && pixel(40, 16) == 0 && pixel(40, 24) == 0);
    // Round ends, which are a bit longer
    CHECK(pixel(18, 20) == blue && pixel(18, 18) != blue && pixel(16, 20) == 0);
    CHECK(pixel(120, 40) == blue && pixel(127, 40) == 0 && pixel(113, 40) == 0);
    // The edge of a diagonal line is smooth
    int steps = 0;
    for (int x = 113; x < 127; x++)
        steps += pixel(x, 40) != 0 && pixel(x, 40) != blue;
    CHECK(steps >= 2);
    CHECK(pixel(30, 60) == blue && pixel(33, 60) == blue && pixel(36, 60) == 0);
    // All of it, the first quarter, and three quarters
    const int centers[] = {60, 160, 260};
    const bool shown[][4] = {{true, true, true, true}, {true, false, false, false}, {true, true, true, false}};
    for (int i = 0; i < 3; i++) {
        const int x = centers[i];
        CHECK(pixel(x, 120) == 0 && pixel(x, 100) == blue && pixel(x, 90) == 0);
        CHECK((pixel(x + 14, 106) == blue) == shown[i][0] && (pixel(x + 14, 134) == blue) == shown[i][1]);
        CHECK((pixel(x - 14, 134) == blue) == shown[i][2] && (pixel(x - 14, 106) == blue) == shown[i][3]);
    }
    CHECK(pixel(60, 180) == 0 && pixel(120, 200) == 0 && pixel(160, 180) == 0);
    show(script.screen, "lines");
}

static void testEffects() {
    const uint16_t red = Color(255, 0, 0).value;
    Script script(GAME
        "    def on_start(self): self.set_tick_time(100)\n"
        "    def on_tick(self): self.score += 1\n"
        "    def on_key(self, key):\n"
        "        if key == KEY_A: self.burst(160, 120, 0xFF0000, 40, 100, 0)\n"
        "        if key == KEY_B: self.shake(6, 200)\n"
        "        if key == KEY_UP:\n"
        "            for x in (-1e9, 0, 319, 1e9): self.burst(x, x, 0xFFFFFF, 1000, 10000, 10000)\n"
        "        if key == KEY_DOWN: self.shake(1000, 100000)\n"
        "        if key == KEY_LEFT: self.pause()\n"
        "    def on_draw(self, screen):\n"
        "        screen.clear(0)\n"
        "        screen.pixel(50 + 100 * self.tick_part, 200, 0x00FF00)\n"
        "        screen.fill_rect(100, 20, 10, 10, 0xFFFFFF, 128)\n"
        "        screen.circle(200, 30, 10, 0x0000FF)\n"
        "        screen.round_rect(20, 20, 30, 20, 100, 0x0000FF)\n"
        "        screen.circle(20, 100, 0, 0x0000FF)\n"
        "        screen.pixel(lerp(10, 20, ease(0.5)), lerp(100, 50, 1), 0x0000FF)\n"
        "        screen.pixel(300 + ease(-1) + ease(5), 50, 0x0000FF)\n" RUN);
    PythonGame *game = script.screen.game;
    const uint16_t blue = Color(0, 0, 255).value, green = Color(0, 255, 0).value;
    // In small steps between two ticks
    int last = -1, steps = 0;
    for (int i = 0; i < 5; i++) {
        script.run(1);
        const int x = findColumns(green, 200, 201).first;
        CHECK(x > last && x >= 50 && x < 150);
        last = x;
        steps++;
    }
    CHECK(game->score() == 0 && steps == 5);
    script.run(1);
    CHECK(game->score() == 1 && findColumns(green, 200, 201).first < 60);
    CHECK(pixel(200, 30) == blue && pixel(200, 21) == blue && pixel(191, 21) == 0 && pixel(209, 38) == 0);
    CHECK(pixel(35, 30) == blue && pixel(20, 20) == 0 && pixel(15, 50) == blue && pixel(301, 50) == blue);
    CHECK(pixel(105, 25) != 0 && pixel(105, 25) != 0xffff);

    script.press(KEY_A);
    script.run(1);
    auto columns = findColumns(red, 100, 140);
    CHECK(columns.first > 150 && columns.second < 170);
    script.run(12);
    columns = findColumns(red, 60, 180);
    CHECK(columns.second - columns.first > 20 && columns.first > 120 && columns.second < 200);
    show(script.screen, "burst");
    // They stand still during a pause
    script.press(KEY_LEFT);
    Effects before = game->effects;
    script.run(10);
    CHECK(memcmp(&before, &game->effects, sizeof(before)) == 0);
    script.press(KEY_B);
    script.run(45);
    CHECK(findColumns(red, 0, 240).second == -1);

    script.press(KEY_B);
    int moved = 0;
    for (int i = 0; i < 12; i++) {
        script.run(1);
        const int left = findColumns(blue, 0, 45).first;
        CHECK(abs(left - 20) <= 6);
        moved += left != 20;
    }
    CHECK(moved > 3);
    script.run(2);
    CHECK(findColumns(blue, 0, 45).first == 20);

    for (int i = 0; i < 200; i++) {
        script.press(i % 2 == 0 ? KEY_UP : KEY_DOWN);
        script.screen.update(i % 7 == 0 ? 60000 : 17);
        script.screen.draw(&display);
    }
    CHECK(script.screen.state == PythonScreen::PLAYING);
}

static void testData() {
    formatCard();
    const std::string values = "{'level': 3, 'name': \"It's \u00e9 \\n\", 'open': [True, None, -1.5, (2, 10 ** 8)], 7: bytearray(b'\\0\\xff')}";
    const std::string text = GAME
        "    def __init__(self): self.data = self.load_data()\n"
        "    def on_start(self):\n"
        "        if self.data != self.load_data(): 1 // 0\n"
        "        if self.data is None: self.score = 1\n"
        "        elif self.data == " + values + ": self.score = 2\n"
        "        elif self.data == 'long' * 500: self.score = 3\n"
        "        self.score += 10 * self.level\n"
        "    def on_draw(self, screen): pass\n"
        "    def on_key(self, key):\n"
        "        if key == KEY_UP: self.save_data(" + values + ")\n"
        "        if key == KEY_DOWN: self.save_data('long' * 500)\n"
        "        if key == KEY_LEFT:\n"
        "            for i in range(100): self.save_data(i)\n"
        "        if key == KEY_B: 1 // 0\n" RUN;
    const char *path = "/saves/Test.py.dat";
    FILINFO info;
    {
        Script script(text);
        CHECK(script.screen.game->score() == 11);
        script.press(KEY_UP);
        script.run(1);
        CHECK(f_stat(path, &info) == FR_OK);
        // A change right after it has to wait
        const uint32_t size = info.fsize;
        script.press(KEY_DOWN);
        script.run(30);
        CHECK(f_stat(path, &info) == FR_OK && info.fsize == size);
        script.run(40);
        CHECK(f_stat(path, &info) == FR_OK && info.fsize == 2003);
        // The end is sooner
        script.press(KEY_UP);
        CHECK(script.screen.finishSave());
    }
    {
        Script script(text, "/saves/Test.py.sav", 3);
        CHECK(script.screen.game->score() == 32);
        script.press(KEY_DOWN);
        // An error also saves, and so does a card that comes back
        script.press(KEY_B);
        CHECK(script.screen.state == PythonScreen::FAILED && script.screen.finishSave());
    }
    {
        Script script(text);
        CHECK(script.screen.game->score() == 13);
        card.type = CARD_NONE;
        script.press(KEY_UP);
        script.run(1);
        CHECK(!script.screen.finishSave());
        card.type = CARD_LARGE;
        card.idle = true;
        CHECK(script.screen.finishSave());
    }
    CHECK(Script(text).screen.game->score() == 12);
    CHECK(Script(text, "/saves/Other.py.sav").screen.game->score() == 11);
    // Files that somebody has changed
    for (const char *broken : {"", "[1, 2", "nothing", "1 // 0", "\xff\xfe", "x = 1"}) {
        writeFile(path, broken);
        Script script(text);
        CHECK(script.screen.state == PythonScreen::PLAYING && script.screen.game->score() == 11);
    }
    writeFile(path, std::string(5000, '('));
    // Not the same as no progress, as the game would replace what it cannot read
    Script script(text);
    CHECK(script.screen.state == PythonScreen::FAILED && strstr(pyError, "MemoryError") != NULL && script.screen.finishSave());
}

static uint8_t openedScreen, openedOption;
static void onOpen(int8_t id, uint8_t option) {
    openedScreen = id;
    openedOption = option;
}

static void press(RomListScreen &screen, uint8_t key) {
    screen.keyPressed(key);
    screen.keyReleased(key);
    screen.draw(&display);
}

// From the list, as a player does it
static void testList(const std::string &examples) {
    testSettings = Settings();
    // The built-in games need no card
    card.insert(CARD_NONE, 0);
    testHighScore = 12480;
    {
        RomListScreen screen(pythonGames, onOpen, NULL, 0, 1);
        CHECK(screen.state == RomListScreen::LIST && screen.count == 3 && screen.selected == 0);
        CHECK(strcmp(screen.cardNote, "No SD card found") == 0);
        press(screen, KEY_RIGHT); // This game has no levels
        CHECK(screen.level == 1);
        press(screen, KEY_DOWN);
        press(screen, KEY_DOWN);
        for (int level : {2, 3, 3}) {
            press(screen, KEY_RIGHT);
            CHECK(screen.level == level);
        }
        show(screen, "list-nocard");
        press(screen, KEY_A);
        CHECK(openedScreen == MINESWEEPERSCREEN && openedOption == 3);
        CHECK(testSettings.lastGame == MINESWEEPERSCREEN && testSettings.lastOption == 3);
        press(screen, KEY_B);
        CHECK(openedScreen == PYTHONSCREEN);
    }
    formatCard();
    {
        // Comes back to the same game and level
        RomListScreen screen(pythonGames, onOpen, NULL, 0, 1);
        CHECK(screen.state == RomListScreen::LIST && screen.cardNote == NULL && screen.selected == 2 && screen.level == 3);
        press(screen, KEY_UP);
        press(screen, KEY_DOWN);
        CHECK(screen.level == 3);
    }

    writeFile("/python/Snake.py", readLocal(examples + "/snake.py"));
    writeFile("/python/Binary.py", std::string("a\0b", 3));
    writeFile("/python/Empty.py", "");
    writeFile("/python/Tetris.py", "x = 1\n");
    writeFile("/python/notes.txt", "x");
    writeFile("/top.py", "x");
    RomListScreen screen(pythonGames, onOpen, NULL, 0, 1);
    const char *titles[] = {"2048", "Binary", "Blocks", "Empty", "Snake", "Tetris", "Tetris"};
    CHECK(screen.count == 7);
    for (int i = 0; i < 7; i++)
        CHECK(strcmp(screen.entries[i].title, titles[i]) == 0);
    // Not the script with the same name
    CHECK(screen.entries[screen.selected].folder == BUILT_IN && screen.level == 3);
    for (int i : {1, 3}) {
        screen.select(i);
        press(screen, KEY_A);
        CHECK(screen.state == RomListScreen::MESSAGE && strcmp(screen.message, "This is not a Python script") == 0);
        press(screen, KEY_A);
    }
    auto play = [](RomListScreen &screen) {
        for (int i = 0; screen.state == RomListScreen::COPYING && i < 100; i++)
            screen.update(17);
        CHECK(screen.state == RomListScreen::PLAYING);
        return static_cast<PythonScreen*>(screen.game);
    };
    screen.select(4);
    show(screen, "list");
    press(screen, KEY_A);
    CHECK(play(screen)->state == PythonScreen::PLAYING);
    press(screen, KEY_SELECT);
    screen.update(17);
    CHECK(screen.state == RomListScreen::LIST && screen.selected == 4);
    // The script was changed on a computer
    writeFile("/python/Snake.py", "x = 1\nx.y\n");
    press(screen, KEY_A);
    CHECK(play(screen)->state == PythonScreen::FAILED && pyErrorLine == 2);
    press(screen, KEY_A);
    screen.update(17);
    CHECK(screen.state == RomListScreen::LIST);

    // The home screen starts the last game, if it is still there
    CHECK(testSettings.lastGame == PYTHONSCREEN && testSettings.lastOption == START_LAST_GAME);
    {
        RomListScreen last(pythonGames, onOpen, NULL, 0, START_LAST_GAME);
        CHECK(play(last)->state == PythonScreen::FAILED && last.option == 1);
    }
    CHECK(f_unlink("/python/Snake.py") == FR_OK);
    RomListScreen last(pythonGames, onOpen, NULL, 0, START_LAST_GAME);
    CHECK(last.state == RomListScreen::LIST && last.count == 6);
}

// Two frames of 4 x 3 pixels, whose first column is empty:  .rb  .bb
//                                                           .r.  .b.
static std::string createPictures() {
    std::string data(sizeof(PicturesHeader) + sizeof(PictureSheet), 0);
    const uint16_t colors[] = {0, Color(255, 0, 0).value, Color(0, 0, 255).value, 0};
    const uint8_t pixels[] = {1, 2, 1, 0, 2, 2, 2, 0};
    PictureSheet sheet = {"dots", 4, 3, 1, 0, 2, 2, 2, 3, (uint32_t)data.size(), (uint32_t)(data.size() + sizeof(colors))};
    PicturesHeader header = {PICTURES_MAGIC, (uint32_t)(data.size() + sizeof(colors) + sizeof(pixels) + 512), 1};
    memcpy(&data[0], &header, sizeof(header));
    memcpy(&data[sizeof(header)], &sheet, sizeof(sheet));
    return data + std::string((const char*)colors, sizeof(colors)) + std::string((const char*)pixels, sizeof(pixels)) + std::string(512, 0);
}

static void testPictures() {
    const std::string source =
        "from gametiger import *\n"
        "DOTS = Sheet('dots')\n"
        "class Test(Game):\n"
        "    def on_start(self):\n"
        "        assert (DOTS.width, DOTS.height, DOTS.frames) == (4, 3, 2)\n"
        "        try: Sheet('dot')\n"
        "        except ValueError: self.score = 1\n"
        "    def on_draw(self, s):\n"
        "        s.clear(0xFFFFFF)\n"
        "        s.sprite(DOTS, 0, 10, 20)\n"
        "        s.sprite(DOTS, 3, 20.5, 20)\n"
        "        s.sprite(DOTS, 0, 30, 20, True)\n"
        "        s.sprite(DOTS, -1, -2, 238)\n"
        "        s.sprite(DOTS, 0, 317, -1, True)\n"
        "        s.tiles(DOTS, bytearray((0, 1, 2, 0)), 2, 40, 20)\n"
        "        s.tiles(DOTS, b'\\1' * 20000, 200, -400, -150)\n"
        "        s.fill_rect(0, 100, 320, 140, 0xFFFFFF)\n"
        "        if self.score == 2: s.background(DOTS, 0, 1, -1)\n"
        "    def on_key(self, key): self.score = 2\n"
        "run(Test)\n";
    const uint16_t red = Color(255, 0, 0).value, blue = Color(0, 0, 255).value, white = 0xffff;
    {
        Script script(addPictures(source, createPictures()));
        script.run(1);
        CHECK(script.screen.state == PythonScreen::PLAYING && script.screen.game->score() == 1);
        script.press(KEY_A);
        script.run(1);
        for (int y = 0; y < DISPLAY_HEIGHT; y++) // The picture covers only two of its rows
            for (int x = 0; x < DISPLAY_WIDTH; x++) {
                const int column = (x + 3) % 4, row = (y + 1) % 3;
                const uint16_t color = pixel(x, y);
                if(y >= 100)
                    CHECK(color == (row == 2 || column == 0 || column == 3 || (row == 1 && column == 2) ? white : column == 1 ? red : blue));
            }
    }
    std::string small = source;
    small.replace(small.find("        s.tiles(DOTS, b'"), small.find("        if self.score") - small.find("        s.tiles(DOTS, b'"), "");
    {
        Script script(addPictures(small, createPictures()));
        script.run(1);
        CHECK(pixel(10, 20) == white && pixel(11, 20) == red && pixel(12, 20) == blue && pixel(11, 21) == red && pixel(12, 21) == white);
        CHECK(pixel(21, 20) == blue && pixel(22, 20) == blue && pixel(21, 21) == blue && pixel(22, 21) == white);
        CHECK(pixel(30, 20) == white && pixel(31, 20) == blue && pixel(32, 20) == red && pixel(32, 21) == red && pixel(31, 21) == white);
        CHECK(pixel(0, 238) == blue && pixel(0, 239) == white && pixel(319, 0) == red);
        CHECK(pixel(45, 20) == red && pixel(41, 23) == blue && pixel(41, 20) == white && pixel(45, 23) == white);
    }
    // Damaged or incomplete files show a message
    const std::string good = createPictures();
    for (size_t size = 0; size < good.size(); size++) {
        Script script(addPictures(small, good.substr(0, size)));
        CHECK(script.screen.state == PythonScreen::FAILED && strstr(pyError, "damaged") != NULL);
    }
    for (int i = 0; i < 3000; i++) {
        std::string bad = good;
        bad[rand() % (sizeof(PicturesHeader) + sizeof(PictureSheet))] = rand();
        Script script(addPictures(small, bad));
        script.run(1);
    }

    // As one file on the card
    formatCard();
    writeFile("/python/Dots.game", addPictures("# Levels: One, Two\n" + std::string(150, '#') + "\n" + small, good));
    RomListScreen list(pythonGames, onOpen, NULL, 0, 1);
    while(list.selected < list.count - 1 && strcmp(list.entries[list.selected].title, "Dots") != 0)
        press(list, KEY_DOWN);
    list.findLevels();
    CHECK(list.levelCount == 2);
    press(list, KEY_A);
    for (int i = 0; i < 100 && list.state != RomListScreen::PLAYING; i++)
        list.update(17);
    CHECK(list.state == RomListScreen::PLAYING);
    list.draw(&display);
    CHECK(((PythonScreen*)list.game)->state == PythonScreen::PLAYING && pixel(11, 20) == red);
}

// The levels that a script offers
static void testLevels() {
    formatCard();
    testSettings = Settings();
    const std::string rest = GAME "    def on_start(self): self.score = self.level\n" DRAW RUN;
    const struct { const char *name; std::string text; std::vector<std::string> levels; } tests[] = {
        {"A", "\xef\xbb\xbf# Levels: Easy, Hard\n" + rest, {"Easy", "Hard"}},
        {"B", "# Test\r\n# levels:Easy ,, Very hard level indeed ,3\r\n" + rest, {"Easy", "Very hard level indeed", "3"}},
        {"C", "# Test\n" + rest, {}},
        {"D", "# Levels:\n" + rest, {}},
        {"E", "# Levels: 1,2,3,4,5,6,7,8\n" + rest, {"1", "2", "3", "4", "5", "6"}},
        {"F", "# Levels: " + std::string(600, 'x'), {std::string(95, 'x')}},
        {"G", std::string(600, '#') + "\n# Levels: Too late\n" + rest, {}},
        {"H", "", {}},
    };
    for (auto &test : tests)
        writeFile((std::string("/python/") + test.name + ".py").c_str(), test.text);
    auto find = [](RomListScreen &screen, const char *name) {
        for (int i = 0; i < screen.count; i++)
            if(strcmp(screen.entries[i].title, name) == 0)
                screen.select(i);
    };
    {
        RomListScreen screen(pythonGames, onOpen, NULL, 0, 1);
        for (auto &test : tests) {
            find(screen, test.name);
            screen.update(17);
            CHECK(screen.levelCount == 0 && !screen.hasLevels);
            for (int i = 0; i < 10; i++)
                screen.update(17);
            CHECK(screen.hasLevels && screen.levelCount == (int)test.levels.size() && screen.level == 1);
            for (size_t i = 0; i < test.levels.size(); i++) {
                CHECK(screen.level == (int)i + 1 && screen.getLevelName() == test.levels[i]);
                show(screen, (std::string("levels-") + test.name).c_str());
                press(screen, KEY_RIGHT);
            }
        }
        // Without waiting
        find(screen, "E");
        press(screen, KEY_RIGHT);
        press(screen, KEY_RIGHT);
        CHECK(screen.level == 3);
        press(screen, KEY_A);
        while(screen.state == RomListScreen::COPYING)
            screen.update(17);
        CHECK(screen.state == RomListScreen::PLAYING && static_cast<PythonScreen*>(screen.game)->game->score() == 3);
        press(screen, KEY_SELECT);
        screen.update(17);
        // Offers the same level again
        for (int i = 0; i < 10; i++)
            screen.update(17);
        CHECK(screen.state == RomListScreen::LIST && screen.level == 3 && screen.levelCount == 6);
        find(screen, "A");
        press(screen, KEY_LEFT);
        CHECK(screen.level == 1);
    }
    // The home screen starts the same level
    CHECK(testSettings.lastGame == PYTHONSCREEN && testSettings.lastOption == START_LAST_GAME - 2);
    {
        RomListScreen last(pythonGames, onOpen, NULL, 0, testSettings.lastOption);
        CHECK(last.state == RomListScreen::PLAYING && last.option == 1 && static_cast<PythonScreen*>(last.game)->game->score() == 3);
    }
    // It has fewer levels now
    writeFile("/python/E.py", "# Levels: 1, 2\n" + rest);
    RomListScreen last(pythonGames, onOpen, NULL, 0, testSettings.lastOption);
    while(last.state == RomListScreen::COPYING)
        last.update(17);
    CHECK(static_cast<PythonScreen*>(last.game)->game->score() == 1);
}

// Plays an example with random keys
static void testExample(const std::string &examples, const char *name, int level = 1) {
    formatCard();
    Script script(readLocal(examples + "/" + name + ".py"), "/saves/Test.py.sav", level);
    CHECK(script.screen.state == PythonScreen::PLAYING);
    show(script.screen, (std::string(name) + "-start").c_str());
    size_t mostMemory = 0;
    int rounds = 0;
    bool wasPlaying = false;
    for (int i = 0; i < 8000; i++) {
        if(rand() % 8 == 0)
            script.press(rand() % KEY_START);
        script.run(1);
        CHECK(script.screen.state == PythonScreen::PLAYING);
        mostMemory = std::max(mostMemory, pyCollect());
        bool playing = script.screen.game->isPlaying();
        rounds += playing && !wasPlaying;
        wasPlaying = playing;
        if(left) {
            left = false; // B leaves from the text at the end, but this goes on
        }
        if(i == 300)
            show(script.screen, name);
    }
    CHECK(rounds > 1);
    fprintf(stderr, "%s: %d rounds, %zu bytes in use\n", name, rounds, mostMemory);
}

// Replaces the last line of a game, which runs it
static std::string changeGame(const std::string &examples, const char *file, const char *run, const char *text) {
    std::string script = readLocal(examples + "/" + file);
    const size_t start = script.rfind(run);
    CHECK(start != std::string::npos);
    return script.substr(0, start) + text;
}

static uint32_t flashScore;
static void onFlashScore(uint32_t score) { flashScore = score; }

// Built-in games need no card, and have their high score in the flash
static void testBuiltIn(const std::string &examples) {
    card.type = CARD_NONE;
    const std::string text = changeGame(examples, "blocks.py", "run(Blocks)",
        "class Test(Blocks):\n"
        "    def on_draw(self, screen):\n"
        "        super().on_draw(screen)\n"
        "        self.save_data(self.score)\n"
        "run(Test)");
    flashScore = 0;
    {
        PythonScreen screen(BLOCKSSCREEN, onOpen, onFlashScore, 30, 2, (const uint8_t*)text.data(), text.size());
        if(screen.state) fprintf(stderr, "DBG %d %s\n", pyErrorLine, pyError);
        CHECK(screen.state == PythonScreen::PLAYING && screen.game->highScore() == 30 && screen.game->getLevel() == 2);
        screen.keyPressed(KEY_A);
        screen.keyReleased(KEY_A);
        for (int i = 0; i < 4; i++) {
            screen.keyPressed(KEY_UP);
            screen.keyReleased(KEY_UP);
            screen.update(17);
            screen.draw(&display);
        }
        CHECK(screen.game->score() > 30 && flashScore == 0);
        // The console deletes the screen right after this
        const uint32_t score = screen.game->score();
        screen.keyPressed(KEY_SELECT);
        CHECK(openedScreen == BLOCKSSCREEN && flashScore == score && screen.finishSave());
    }
    card.type = CARD_LARGE;
    card.idle = true;

    // One with the same name on the card replaces it in the list
    formatCard();
    auto check = [](int count, int builtIn) {
        RomListScreen screen(pythonGames, onOpen, NULL, 0, 1);
        CHECK(screen.count == count);
        int found = 0;
        for (int i = 0; i < count; i++)
            found += strcasecmp(screen.entries[i].title, "Blocks") == 0 && RomListScreen::isBuiltIn(screen.entries[i]);
        CHECK(found == builtIn);
    };
    check(3, 1);
    writeFile("/python/Blocks (my version).py", text);
    check(4, 1);
    writeFile("/python/blocks.py", text);
    check(4, 0);
    writeFile("/python/Tetris.py", text); // This built-in one is not a script
    check(5, 0);
}

// The progress of a built-in game is in the flash
static void testResume(const std::string &examples) {
    memset(gameFlash, 0xff, sizeof(gameFlash));
    const std::string text = readLocal(examples + "/2048.py");
    auto start = [&] { return std::unique_ptr<PythonScreen>(new PythonScreen(SLIDE2048SCREEN, onOpen, onFlashScore, 5000, 1, (const uint8_t*)text.data(), text.size())); };
    auto press = [](PythonScreen &screen, uint8_t key) {
        screen.keyPressed(key);
        screen.keyReleased(key);
        screen.update(17);
        screen.draw(&display);
    };
    auto count = [] {
        int games = 0;
        for (int sector = 0; sector < GAME_SAVE_SECTORS; sector++)
            games += readGameSector(sector)[0] != 0xff;
        return games;
    };
    uint32_t score;
    {
        auto screen = start();
        CHECK(screen->state == PythonScreen::PLAYING && screen->game->score() == 0);
        for (int i = 0; i < 40; i++)
            press(*screen, i % 4);
        score = screen->game->score();
        CHECK(score > 20);
        screen->keyPressed(KEY_SELECT);
    } // Deleted without a further update, like the console does
    CHECK(count() > 0);
    {
        auto screen = start();
        CHECK(screen->game->isPlaying() && screen->game->score() == score);
        screen->draw(&display);
        // Again after a pause, even if the console is switched off then
        for (int i = 0; i < 40; i++)
            press(*screen, i % 4);
        CHECK(screen->game->score() > score);
        score = screen->game->score();
        int erases = gameErases;
        press(*screen, KEY_START);
        CHECK(gameErases > erases);
        std::vector<uint8_t> paused(gameFlash, gameFlash + sizeof(gameFlash));
        // Starting again replaces it
        press(*screen, KEY_DOWN);
        press(*screen, KEY_A);
        CHECK(screen->game->isPlaying() && screen->game->score() == 0);
        // While playing, not more often than every 20 seconds
        int writes = 0;
        for (int i = 0; i < 4000 && screen->game->isPlaying(); i++) {
            erases = gameErases;
            press(*screen, i % 40 < 38 ? 1 + i % 2 : i % 4); // Slowly fills the board
            writes += gameErases != erases;
        }
        CHECK(writes >= 1 && writes <= 5);
        screen.reset();
        memcpy(gameFlash, paused.data(), sizeof(gameFlash));
    }
    CHECK(start()->game->score() == score);
    // A record that is broken
    memset(gameFlash, 0, sizeof(gameFlash));
    CHECK(start()->game->score() == 0);
    memset(gameFlash, 0xff, sizeof(gameFlash));
}

// The rules of the built-in games, checked in Python. An error there ends the script.
static void testGameRules(const std::string &examples) {
    formatCard();
    const struct { const char *file, *run, *text; } tests[] = {
        {"blocks.py", "run(Blocks)",
            "class Test(Blocks):\n"
            "    tested = False\n"
            "    def on_update(self, ms):\n"
            "        if Test.tested: return super().on_update(ms)\n"
            "        Test.tested = True\n"
            "        super().on_start()\n"
            "        kinds = [self.kind] + self.next + [self.draw_piece() for i in range(10)]\n"
            "        assert sorted(kinds[:7]) == sorted(kinds[7:14]) == [1, 2, 3, 4, 5, 6, 7]\n"
            // Four turns lead back, in the open
            "        for kind in range(1, 8):\n"
            "            self.new_piece(kind)\n"
            "            self.y = 5\n"
            "            before = sorted(self.cells)\n"
            "            for i in range(4): self.rotate()\n"
            "            assert sorted(self.cells) == before and self.y == 5\n"
            // At both walls
            "            for key in (KEY_LEFT, KEY_RIGHT):\n"
            "                for i in range(4):\n"
            "                    self.rotate()\n"
            "                    for j in range(12): self.on_key_held(key)\n"
            "                    xs = [self.x + x for x, y in self.cells]\n"
            "                    assert min(xs) >= 0 and max(xs) < COLUMNS\n"
            "                    assert min(xs) == 0 if key == KEY_LEFT else max(xs) == COLUMNS - 1\n"
            // Four full rows with a bar in the last column, and a block above them
            "        self.board = bytearray(COLUMNS * ROWS)\n"
            "        for y in range(16, 20):\n"
            "            for x in range(9): self.board[x + y * COLUMNS] = 3\n"
            "        self.board[4 + 15 * COLUMNS] = 6\n"
            "        self.score = 0\n"
            "        self.new_piece(1)\n"
            "        self.rotate()\n"
            "        for i in range(9): self.on_key(KEY_RIGHT)\n"
            "        assert self.ground + min(y for x, y in self.cells) == 16\n"
            "        way = self.ground\n"
            "        self.on_key(KEY_UP)\n"
            "        assert self.full == [16, 17, 18, 19] and self.score == 800 + 2 * way and self.kind == 0\n"
            "        for key in range(6): self.on_key(key); self.on_key_held(key)\n" // Nothing happens now
            "        for i in range(20): self.on_update(17)\n"
            "        assert self.lines == 4 and not self.full and self.kind\n"
            "        assert list(self.board) == [6 if i == 4 + 19 * COLUMNS else 0 for i in range(200)]\n"
            // Holding works once for each piece
            "        first = self.kind\n"
            "        self.on_key(KEY_B)\n"
            "        assert self.held == first\n"
            "        second = self.kind\n"
            "        self.on_key(KEY_B)\n"
            "        assert self.held == first and self.kind == second\n"
            "        self.on_key(KEY_UP)\n"
            "        third = self.kind\n"
            "        self.on_key(KEY_B)\n"
            "        assert self.held == third and self.kind == first\n"
            // Falls by itself, and stays after a while
            "        self.board = bytearray(COLUMNS * ROWS)\n"
            "        self.new_piece(2)\n"
            "        for i in range(20 * 800 // 17): self.on_update(17)\n"
            "        assert self.board[4 + 19 * COLUMNS] == 2 and self.board[5 + 18 * COLUMNS] == 2\n"
            "        self.lines = 9\n"
            "        self.set_speed()\n"
            "        speed = self.fall_ms\n"
            "        self.lines = 10\n"
            "        self.set_speed()\n"
            "        assert self.speed == 2 and self.fall_ms < speed\n"
            "        self.lines = 0\n"
            "        self.board = bytearray(b'\\1' * COLUMNS * ROWS)\n"
            "        self.new_piece(1)\n"
            "        assert not self.is_playing()\n"
            "run(Test)"},
        {"garden_snake.py", "run(GardenSnake)",
            "class Test(GardenSnake):\n"
            "    def step(self, count=1):\n"
            "        for i in range(count):\n"
            "            before = self.body[-1]\n"
            "            for j in range(40):\n"
            "                self.on_update(17)\n"
            "                if self.body[-1] != before: break\n"
            "            self.check_all()\n"
            "    def check_all(self):\n"
            "        count = 0\n"
            "        for y in range(ROWS):\n"
            "            for x in range(COLUMNS):\n"
            "                snake = (x, y) in self.body\n"
            "                assert (self.board[x + y * COLUMNS] >= SNAKE) == snake\n"
            "                count += snake\n"
            "        assert count == len(self.body)\n"
            "        assert len(self.path) == 2 * len(self.body) - (3 if self.part < 1 else 1)\n"
            "    tested = False\n"
            "    def on_update(self, ms):\n"
            "        if Test.tested: return super().on_update(ms)\n"
            "        Test.tested = True\n"
            "        super().on_start()\n"
            "        self.apple = (0, 12)\n"
            "        self.step()\n"
            "        assert self.body == [(9, 7), (10, 7), (11, 7)]\n"
            // Two quick turns lead back, next to itself
            "        for key in (KEY_LEFT, KEY_RIGHT, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_UP): self.on_key(key)\n"
            "        assert self.turns == [(0, -1), (-1, 0)]\n"
            "        self.step(3)\n"
            "        assert self.body == [(11, 6), (10, 6), (9, 6)]\n"
            // Over the edges
            "        self.step(12)\n"
            "        assert self.body[-1] == (17, 6)\n"
            "        self.on_key(KEY_UP)\n"
            "        self.step(8)\n"
            "        assert self.body[-1] == (17, 11)\n"
            // Fruit
            "        self.on_key(KEY_LEFT)\n"
            "        for i in range(1, 18):\n"
            "            self.apple = (18 - i, 11)\n"
            "            self.special = None\n"
            "            self.step()\n"
            "        self.apple = (3, 3)\n"
            "        self.step(3)\n"
            "        assert self.score == 17 and len(self.body) == 20\n"
            "        self.special = self.body[-1]\n"
            "        self.is_berry = True\n"
            "        self.special_ms = 5000\n"
            "        self.step(3)\n"
            "        assert self.score == 20 and len(self.body) == 14 and not self.special\n"
            "        self.special = self.body[-1]\n"
            "        self.is_berry = False\n"
            "        self.special_ms = 5000\n"
            "        self.step(4)\n"
            "        assert self.score == 25 and len(self.body) == 15\n"
            "        self.special = (1, 1)\n"
            "        self.special_ms = 100\n"
            "        self.step(2)\n"
            "        assert not self.special\n"
            // Into its own end, which moves away, and then into a bush
            "        super().on_start()\n"
            "        self.apple = (0, 12)\n"
            "        self.grow = 1\n"
            "        self.step()\n"
            "        for key in (KEY_UP, KEY_LEFT, KEY_DOWN, KEY_RIGHT) * 3:\n"
            "            self.on_key(key)\n"
            "            self.step()\n"
            "        assert self.is_playing() and len(self.body) == 4\n"
            "        x, y = self.body[-1]\n"
            "        self.board[x + 1 + y * COLUMNS] = BUSH\n"
            "        for i in range(17): self.on_update(17)\n"
            "        assert self.is_playing()\n"
            "        self.on_key(KEY_DOWN)\n" // Just in time
            "        self.step()\n"
            "        assert self.is_playing() and self.body[-1] == (x, y + 1)\n"
            "        self.board[x + (y + 2) * COLUMNS] = BUSH\n"
            "        for i in range(40): self.on_update(17)\n"
            "        assert not self.is_playing()\n"
            // Nothing is free
            "        self.board = bytearray(b'\\2' * COLUMNS * ROWS)\n"
            "        assert self.free_cell() is None\n"
            "        self.board[77] = 1\n"
            "        assert self.free_cell() == (17, 3)\n"
            "run(Test)"},
        {"2048.py", "run(Slide2048)",
            "class Test(Slide2048):\n"
            "    tested = False\n"
            "    def on_update(self, ms):\n"
            "        if Test.tested: return super().on_update(ms)\n"
            "        Test.tested = True\n"
            "        def check(before, key, after, points):\n"
            "            self.board = before + [0] * (16 - len(before))\n"
            "            score = self.score\n"
            "            self.slide(key)\n"
            "            board = self.board[:]\n"
            "            if points is not None:\n"
            "                board[self.pops[-1]] = 0\n"
            "                assert self.score == score + points\n"
            "            assert board == after + [0] * (16 - len(after))\n"
            "        check([1, 1, 1, 1], KEY_LEFT, [2, 2], 8)\n"
            "        check([1, 0, 1, 2], KEY_LEFT, [2, 2], 4)\n"
            "        check([1, 0, 1, 2], KEY_RIGHT, [0, 0, 2, 2], 4)\n"
            "        check([2, 1, 1, 1], KEY_RIGHT, [0, 2, 1, 2], 4)\n"
            "        check([3, 1, 2, 4, 3, 1, 0, 0, 0, 1, 0, 0, 3], KEY_UP, [4, 2, 2, 4, 3, 1], 20)\n"
            "        check([3, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 3], KEY_DOWN, [0] * 8 + [3, 0, 0, 0, 4], 16)\n"
            "        check([1, 2, 1, 2], KEY_LEFT, [1, 2, 1, 2], None)\n"
            "        self.undos = 1\n"
            "        self.score = 100\n"
            "        self.board = [1, 1] + [0] * 14\n"
            "        self.on_key(KEY_LEFT)\n"
            "        assert self.score == 104\n"
            "        self.on_key(KEY_B)\n"
            "        assert self.score == 100 and self.board == [1, 1] + [0] * 14 and self.undos == 0\n"
            "        self.on_key(KEY_LEFT)\n"
            "        self.on_key(KEY_B)\n"
            "        assert self.score == 104\n"
            "        self.board = [1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 3, 4, 5, 6, 7, 7]\n"
            "        assert self.can_move()\n"
            "        self.board = [1, 2, 3, 4, 5, 6, 7, 8, 1, 2, 3, 4, 5, 6, 7, 8]\n"
            "        assert not self.can_move()\n"
            "        self.board = [0, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 15]\n"
            "        self.on_key(KEY_RIGHT)\n"
            "        assert self.board[15] == 16 and self.is_playing()\n"
            "        self.board = [1, 1, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]\n"
            "        self.on_key(KEY_LEFT)\n"
            "        assert not self.is_playing() or self.can_move()\n"
            "        self.game_over()\n"
            "run(Test)"},
        {"minesweeper.py", "run(Minesweeper)",
            "class Test(Minesweeper):\n"
            "    tested = False\n"
            "    def on_update(self, ms):\n"
            "        if Test.tested: return super().on_update(ms)\n"
            "        Test.tested = True\n"
            "        for i in range(20):\n"
            "            super().on_start()\n"
            "            first = random_int(self.columns * self.rows)\n"
            "            self.x = first % self.columns\n"
            "            self.y = first // self.columns\n"
            "            self.on_key(KEY_A)\n"
            "            assert len(set(self.mines)) == self.mine_count and self.near[first] == 0\n"
            "            assert not any(self.distance(m, first) <= 1 for m in self.mines)\n"
            "            for j in range(60): super().on_update(17)\n"
            "            assert not self.changes\n"
            "            for j in range(len(self.shown)):\n"
            "                assert self.near[j] >= 0 and (self.shown[j] == CLOSED or self.shown[j] == self.near[j])\n"
            "                assert self.near[j] == sum(k in self.mines for k in self.around(j)) \n"
            "                assert self.shown[j] == CLOSED or j not in self.mines\n"
            "        # Flags stop opening, and a number with all flags opens the rest\n"
            "        super().on_start()\n"
            "        self.near = bytearray(self.columns * self.rows)\n"
            "        self.mines = [0]\n"
            "        self.mine_count = 1\n"
            "        for j in self.around(0): self.near[j] = 1\n"
            "        self.x = self.y = 0\n"
            "        self.on_key(KEY_B)\n"
            "        assert self.shown[0] == FLAG\n"
            "        self.on_key(KEY_A)\n"
            "        assert not self.ending\n"
            "        self.x = 1\n"
            "        self.on_key(KEY_A)\n"
            "        super().on_update(17)\n"
            "        assert self.shown[1] == 1 and sum(self.is_open) == 1\n"
            "        self.on_key(KEY_A)\n"
            "        assert self.ending and self.is_won and self.score == 400 * self.level\n"
            "        # With a wrong flag\n"
            "        super().on_start()\n"
            "        self.near = bytearray(self.columns * self.rows)\n"
            "        self.mines = [0]\n"
            "        for j in self.around(0): self.near[j] = 1\n"
            "        self.x = 1\n"
            "        self.y = 0\n"
            "        self.on_key(KEY_A)\n"
            "        super().on_update(17)\n"
            "        self.x = 2\n"
            "        self.on_key(KEY_B)\n"
            "        self.x = 1\n"
            "        self.on_key(KEY_A)\n"
            "        assert self.ending and not self.is_won\n"
            "        for j in range(100): super().on_update(17)\n"
            "        assert not self.is_playing() and self.shown[0] == MINE and self.shown[2] == WRONG\n"
            "run(Test)"},
        {"tic_tac_toe.py", "run(TicTacToe)",
            "class Test(TicTacToe):\n"
            "    tested = False\n"
            "    games = 0\n"
            "    def explore(self, board, turn):\n"
            "        # All moves of the player, against the best ones of the computer\n"
            "        if find_row(board, 1): raise ValueError(str(board))\n"
            "        if find_row(board, 2) or 0 not in board:\n"
            "            Test.games += 1\n"
            "            return\n"
            "        if turn == 2:\n"
            "            before = board[:]\n"
            "            cell = best_move(board, 2)\n"
            "            assert board == before and not board[cell]\n"
            "            board[cell] = 2\n"
            "            self.explore(board, 1)\n"
            "            board[cell] = 0\n"
            "        else:\n"
            "            for i in range(9):\n"
            "                if not board[i]:\n"
            "                    board[i] = 1\n"
            "                    self.explore(board, 2)\n"
            "                    board[i] = 0\n"
            "    def on_update(self, ms):\n"
            "        if Test.tested: return super().on_update(ms)\n"
            "        Test.tested = True\n"
            "        self.explore([0] * 9, 1)\n"
            "        self.explore([0] * 9, 2)\n"
            "        assert Test.games > 100\n"
            "        self.level_points = self.score\n"
            "        self.starter = 1\n"
            "        self.new_round()\n"
            "        self.board = [1, 1, 0, 2, 2, 0, 0, 0, 0]\n"
            "        self.selected = 2\n"
            "        self.on_key(KEY_A)\n"
            "        assert self.row == (0, 1, 2) and self.results == [1] and self.score == 3 * self.level\n"
            "        self.on_key(KEY_A)\n"
            "        for i in range(100): super().on_update(17)\n"
            "        assert self.starter == 2 and not self.is_over\n"
            "        self.results = [1, 2, 3, 1]\n"
            "        self.board = [2, 1, 2, 2, 1, 1, 1, 0, 1]\n"
            "        self.turn = 2\n"
            "        self.play(7)\n"
            "        assert self.results == [1, 2, 3, 1, 3] and not self.row and self.score == 4 * self.level\n"
            "        for i in range(100): super().on_update(17)\n"
            "        assert not self.is_playing()\n"
            "run(Test)"},
    };
    for (auto &test : tests) {
        Script script(changeGame(examples, test.file, test.run, test.text));
        CHECK(script.screen.state == PythonScreen::PLAYING);
        script.press(KEY_A);
        script.run(1);
        CHECK(script.screen.state == PythonScreen::PLAYING && !script.screen.game->isPlaying()); // All of them end
    }
}

// A simple computer player, which gets far enough to see all parts of the games
static void testPlayers(const std::string &examples, int level) {
    const struct { const char *name, *file, *run, *text; uint32_t score; } tests[] = {
        {"blocks", "blocks.py", "run(Blocks)",
            "class Player(Blocks):\n"
            "    def new_piece(self, kind):\n"
            "        super().new_piece(kind)\n"
            "        self.wait = 10\n"
            "    def on_update(self, ms):\n"
            "        super().on_update(ms)\n"
            "        self.wait -= 1\n"
            "        if self.wait or not self.kind or not self.is_playing(): return\n"
            "        best = None\n"
            "        cells = self.cells\n"
            "        for turns in range(4):\n"
            "            for x in range(-2, COLUMNS):\n"
            "                if not self.fits(cells, x, 0): continue\n"
            "                y = 0\n"
            "                while self.fits(cells, x, y + 1): y += 1\n"
            "                value = 0\n"
            "                for cx, cy in cells:\n"
            "                    value += 3 * (y + cy)\n"
            "                    if (cx, cy + 1) not in cells and y + cy + 1 < ROWS and not self.board[x + cx + (y + cy + 1) * COLUMNS]: value -= 30\n"
            "                    if x + cx in (0, COLUMNS - 1) or self.board[x + cx - 1 + (y + cy) * COLUMNS]: value += 2\n"
            "                if best is None or value > best[0]: best = (value, cells, x)\n"
            "            cells = turn(cells, self.size)\n"
            "        if best is None: return\n"
            "        self.try_move(best[1], best[2], self.y)\n"
            "        self.on_key(KEY_UP)\n"
            "run(Player)", 1000},
        {"garden", "garden_snake.py", "run(GardenSnake)",
            "class Player(GardenSnake):\n"
            "    def leave(self, ms):\n"
            "        x, y = self.last\n"
            "        goal = self.special or self.apple\n"
            "        best = None\n"
            "        for dx, dy in MOVES.values():\n"
            "            if (-dx, -dy) == self.move: continue\n"
            "            nx, ny = (x + dx) % COLUMNS, (y + dy) % ROWS\n"
            "            if self.board[nx + ny * COLUMNS] >= BUSH: continue\n"
            "            way = abs(nx - goal[0]) + abs(ny - goal[1])\n"
            "            way += random_int(3)\n"
            "            for ax, ay in MOVES.values():\n"
            "                way += (self.board[(nx + ax) % COLUMNS + (ny + ay) % ROWS * COLUMNS] >= BUSH)\n"
            "            if best is None or way < best[0]: best = (way, (dx, dy))\n"
            "        if best: self.turns = [best[1]]\n"
            "        super().leave(ms)\n"
            "run(Player)", 10},
        {"2048", "2048.py", "run(Slide2048)",
            "class Player(Slide2048):\n"
            "    def on_update(self, ms):\n"
            "        super().on_update(ms)\n"
            "        if self.time < 300: return\n"
            "        for key in (KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_UP):\n"
            "            before = self.board\n"
            "            self.on_key(key)\n"
            "            if self.board is not before or not self.is_playing(): return\n"
            "run(Player)", 1000},
        {"mines", "minesweeper.py", "run(Minesweeper)",
            "class Player(Minesweeper):\n"
            "    # Knows where the mines are\n"
            "    def on_update(self, ms):\n"
            "        super().on_update(ms)\n"
            "        if self.ending or random_int(4): return\n"
            "        index = random_int(len(self.shown))\n"
            "        if self.near is not None and index in self.mines:\n"
            "            if self.shown[index] == FLAG: return\n"
            "            self.x = index % self.columns\n"
            "            self.y = index // self.columns\n"
            "            self.on_key(KEY_B)\n"
            "            return\n"
            "        for i in range(len(self.shown)):\n"
            "            index = (index + 1) % len(self.shown)\n"
            "            if self.shown[index] == CLOSED and (self.near is None or index not in self.mines): break\n"
            "        self.x = index % self.columns\n"
            "        self.y = index // self.columns\n"
            "        self.on_key(KEY_A)\n"
            "run(Player)", 200},
        {"tic", "tic_tac_toe.py", "run(TicTacToe)",
            "class Player(TicTacToe):\n"
            "    def on_update(self, ms):\n"
            "        super().on_update(ms)\n"
            "        if self.turn == 1 and not self.is_over and self.turn_ms > 400:\n"
            "            self.selected = best_move(self.board, 1)\n"
            "            self.on_key(KEY_A)\n"
            "run(Player)", 3},
    };
    formatCard();
    for (auto &test : tests) {
        const std::string text = changeGame(examples, test.file, test.run, test.text);
        Script script(text, "/saves/Test.py.sav", level);
        CHECK(script.screen.state == PythonScreen::PLAYING);
        script.press(KEY_A);
        uint32_t best = 0;
        size_t mostMemory = 0;
        bool isShown = false, isEffectShown = false;
        for (int i = 0; i < 4000; i++) {
            script.run(1);
            CHECK(script.screen.state == PythonScreen::PLAYING);
            const uint32_t score = script.screen.game->score();
            if(i % 10 == 0)
                mostMemory = std::max(mostMemory, pyCollect());
            if(!isShown && score > test.score / 2) {
                show(script.screen, (std::string(test.name) + std::to_string(level)).c_str());
                isShown = true;
            }
            if(!isEffectShown && score >= best + test.score / 10 && score > test.score / 2) {
                script.run(6);
                show(script.screen, (std::string(test.name) + std::to_string(level) + "-effect").c_str());
                isEffectShown = true;
            }
            best = std::max(best, score);
            if(!script.screen.game->isPlaying())
                script.press(KEY_A);
        }
        show(script.screen, (std::string(test.name) + std::to_string(level) + "-end").c_str());
        fprintf(stderr, "%s, level %d: best %u, %zu bytes in use\n", test.name, level, (unsigned)best, mostMemory);
        CHECK(best > test.score / 2); // Far below the usual results, as luck plays a role
    }
}

// Ninja Frog: its rules, and a player that cannot lose, in all stages
static void testFrog(const std::string &examples, int stage) {
    const std::string pictures = readLocal(examples + "/ninja_frog.pic");
    if(stage == 1) {
        int number = 0;
        for (const Stage &map : readStages(readLocal(examples + "/ninja_frog.py"))) {
            number++;
            for (const std::string &thing : findUnreachable(map)) {
                fprintf(stderr, "Stage %d: cannot reach %s\n", number, thing.c_str());
                CHECK(!"Every fruit, checkpoint and goal has to be in reach");
            }
        }
        CHECK(number == 5);

        Script rules(addPictures(changeGame(examples, "ninja_frog.py", "run(NinjaFrog)",
            "class Test(NinjaFrog):\n"
            "    def play(self, frames, *keys):\n"
            "        self.keys = keys\n"
            "        for i in range(frames): super().on_update(16)\n"
            "    def is_held(self, key): return key in self.keys\n"
            "    def jump_height(self, frames):\n"
            "        self.play(60)\n"
            "        start = self.body.y\n"
            "        self.on_key(KEY_A)\n"
            "        self.play(frames, KEY_A)\n"
            "        self.on_key_released(KEY_A)\n"
            "        top = start\n"
            "        for i in range(60):\n"
            "            self.play(1)\n"
            "            top = min(top, self.body.y)\n"
            "        assert self.body.y == start\n"
            "        return start - top\n"
            "    def on_update(self, ms):\n"
            "        self.enemies = []\n"
            "        self.keys = ()\n"
            "        assert self.jump_height(3) < 32 < 45 < self.jump_height(18) < 52\n"
            "        self.on_key(KEY_A)\n" // Twice
            "        self.play(18)\n"
            "        self.on_key(KEY_A)\n"
            "        self.play(18)\n"
            "        assert self.is_double and not self.can_double\n"
            "        self.play(60)\n"
            "        x = self.body.x\n"
            "        self.play(60, KEY_RIGHT)\n"
            "        assert 90 < self.body.x - x < 125 and not self.flip\n"
            "        assert self.fruits == 1 and self.score == 10\n" // The low one on the way
            "        self.play(20, KEY_LEFT)\n"
            "        assert self.flip\n"
            "        for speed, gone in (100, True), (0, False):\n" // From above, or from the side
            "            self.play(100)\n"
            "            enemy = Enemy('m', 5, 12)\n"
            "            self.enemies = [enemy]\n"
            "            self.body.x = enemy.body.x\n"
            "            self.body.y = enemy.body.y - (28 if gone else 4)\n"
            "            self.body.vy = speed\n"
            "            hearts = self.hearts\n"
            "            self.safe_ms = 0\n"
            "            self.play(5)\n"
            "            assert enemy.dead == gone and self.hearts == hearts - (not gone)\n"
            "        self.play(100)\n"
            "        self.enemies = []\n"
            "        self.fruits = FRUITS_FOR_HEART - 1\n"
            "        self.things[1].append(('f', 200, 180))\n"
            "        self.body.x = 200\n"
            "        self.body.y = 180\n"
            "        self.play(1)\n"
            "        assert self.hearts == START_HEARTS\n"
            "        self.safe_ms = 0\n"
            "        self.body.y = self.height + 30\n" // Into a hole, and back to the start
            "        self.play(1)\n"
            "        assert self.hearts == START_HEARTS - 1 and self.body.x == self.home[0]\n"
            "        self.hearts = 1\n"
            "        self.safe_ms = 0\n"
            "        self.hurt(1)\n"
            "        assert self.is_playing()\n"
            "        self.play(100)\n"
            "        assert not self.is_playing()\n"
            "run(Test)"), pictures));
        CHECK(rules.screen.state == PythonScreen::PLAYING);
        rules.press(KEY_A);
        rules.run(1);
        CHECK(rules.screen.state == PythonScreen::PLAYING && !rules.screen.game->isPlaying());
    }

    Script script(addPictures(changeGame(examples, "ninja_frog.py", "run(NinjaFrog)",
        "class Player(NinjaFrog):\n"
        "    way = 1\n"
        "    hold = 0\n"
        "    back = 0\n"
        "    def is_held(self, key):\n"
        "        if key == KEY_LEFT: return self.back > 0\n"
        "        return key == KEY_RIGHT and self.back <= 0\n"
        "    def on_update(self, ms):\n"
        "        self.hearts = 3\n"
        "        body = self.body\n"
        "        self.back -= 1\n"
        "        ahead = body.x + 34\n"
        "        feet = body.y + 24\n"
        "        danger = body.on_wall or not any(self.world.is_solid(ahead, feet + 8 + i * 16) for i in range(4))\n"
        "        for group in self.things[int(body.x) // 128:int(body.x) // 128 + 2]:\n"
        "            for letter, x, y in group:\n"
        "                if letter == '^' and 0 < x - body.x < 34 and abs(y - body.y) < 20: danger = True\n"
        "        for enemy in self.enemies:\n"
        "            if not enemy.dead and 0 < enemy.body.x - body.x < 60 and abs(enemy.body.y - body.y) < 40: danger = True\n"
        "        if danger and (body.on_ground or body.vy > 20) and not self.wish_ms:\n"
        "            self.on_key(KEY_A)\n"
        "        if body.on_wall and random_int(30) == 0: self.back = 20 + random_int(30)\n"
        "        super().on_update(ms)\n"
        "    def win(self):\n"
        "        super().win()\n"
        "        print('won', self.stage)\n"
        "run(Player)"), pictures), "/saves/Test.py.sav", stage);
    CHECK(script.screen.state == PythonScreen::PLAYING);
    script.press(KEY_A);
    size_t mostMemory = 0;
    int frames = 0;
    const std::string name = "frog" + std::to_string(stage);
    for (uint32_t score = 0; frames < 12000; frames++) {
        script.run(1);
        CHECK(script.screen.state == PythonScreen::PLAYING);
        if(frames % 10 == 0)
            mostMemory = std::max(mostMemory, pyCollect());
        if(frames == 400 || frames == 900 || frames == 1500)
            show(script.screen, (name + "-" + std::to_string(frames)).c_str());
        const uint32_t next = script.screen.game->score();
        if(next >= score + 150 || !script.screen.game->isPlaying()) // The bonus at the goal
            break;
        score = next;
    }
    script.run(60);
    show(script.screen, (name + "-goal").c_str());
    fprintf(stderr, "Ninja Frog, stage %d: %d seconds, %u points, %zu bytes in use\n", stage, frames * 17 / 1000, (unsigned)script.screen.game->score(), mostMemory);
    CHECK(frames < 12000);
    script.run(300);
    CHECK(script.screen.state == PythonScreen::PLAYING && script.screen.game->isPlaying() == (stage < 5));
}

// A long snake must fit into the memory
static void testLongSnake(const std::string &examples) {
    formatCard();
    std::string text = readLocal(examples + "/snake.py");
    text.replace(text.find("run(Snake)"), 10,
        "class Long(Snake):\n"
        "    def on_start(self):\n"
        "        super().on_start()\n"
        "        self.body = [(x, y) for y in range(ROWS) for x in range(COLUMNS // 2)]\n"
        "        self.set_tick_time(0)\n"
        "run(Long)");
    Script script(text);
    script.press(KEY_A);
    script.run(20);
    CHECK(script.screen.state == PythonScreen::PLAYING);
    show(script.screen, "long");
    fprintf(stderr, "Snake with 300 parts: %zu bytes in use\n", pyCollect());
}

// Pieces of Blocks have to look the same in all cells before and after they land
static void testLandedBlocks(const std::string &examples) {
    formatCard();
    // Shows the same cells first as the falling piece, and then as a part of the board
    Script script(changeGame(examples, "blocks.py", "run(Blocks)",
        "class Test(Blocks):\n"
        "    def on_start(self):\n"
        "        super().on_start()\n"
        "        self.lands = False\n"
        "    def on_key(self, key):\n"
        "        self.lands = True\n"
        "    def on_update(self, ms):\n"
        "        self.kind = 0 if self.lands else 1\n"
        "        self.cells = [(x, y) for y in range(ROWS) for x in range(COLUMNS)]\n"
        "        self.x = self.y = self.shown_x = self.shown_y = self.ground = 0\n"
        "        self.board = bytearray((1 if self.lands else 0,) * (COLUMNS * ROWS))\n"
        "run(Test)"));
    script.press(KEY_A);
    script.run(2);
    std::vector<uint16_t> falling;
    for (int y = 0; y < 240; y++)
        for (int x = 100; x < 220; x++)
            falling.push_back(pixel(x, y));
    script.press(KEY_A);
    script.run(2);
    CHECK(script.screen.state == PythonScreen::PLAYING);
    show(script.screen, "landed");
    int different = 0;
    for (int y = 0; y < 240; y++)
        for (int x = 100; x < 220; x++)
            different += falling[y * 120 + x - 100] != pixel(x, y);
    if(different > 0)
        fprintf(stderr, "Landed blocks: %d pixels are different\n", different);
    CHECK(different == 0);
}

// The complete game in the guide has to work
static void testGuide(const std::string &path) {
    std::string text = readLocal(path);
    size_t start = text.find("```python\n") + 10;
    Script script(text.substr(start, text.find("```", start) - start));
    // The first rock can hit the player
    for (int i = 0; i < 20 && script.screen.game->highScore() == 0; i++) {
        script.press(KEY_A);
        script.run(300);
        CHECK(script.screen.state == PythonScreen::PLAYING);
    }
    CHECK(script.screen.game->highScore() > 0);
    show(script.screen, "guide");
}

// Usage: python_test folder-with-examples [folder for screenshots]
//        python_test --frog stage folder-with-examples [folder for screenshots]
//        python_test --players level folder-with-examples [folder for screenshots]
int main(int argc, char **argv) {
    CHECK(argc > 1);
    if(!freopen("/dev/null", "w", stdout))
        return 1;
    if(argc > 3 && strcmp(argv[1], "--players") == 0) {
        folder = argc > 4 ? argv[4] : "";
        const int level = atoi(argv[2]);
        testPlayers(argv[3], level);
        testExample(argv[3], level == 1 ? "blocks" : level == 2 ? "garden_snake" : "2048");
        testExample(argv[3], level == 1 ? "minesweeper" : "tic_tac_toe", level == 2 ? 4 : level);
        return 0;
    }
    if(argc > 3 && strcmp(argv[1], "--frog") == 0) {
        folder = argc > 4 ? argv[4] : "";
        formatCard();
        testFrog(argv[3], atoi(argv[2]));
        return 0;
    }
    folder = argc > 2 ? argv[2] : "";
    formatCard();
    testErrors();
    testStop();
    testParts();
    testDrawing();
    testWorld();
    testPictures();
    testText();
    testRules();
    testLines();
    testEffects();
    testData();
    testLevels();
    testList(argv[1]);
    testExample(argv[1], "snake");
    testExample(argv[1], "catch");
    testBuiltIn(argv[1]);
    testResume(argv[1]);
    testGameRules(argv[1]);
    testLongSnake(argv[1]);
    testLandedBlocks(argv[1]);
    testGuide(std::string(argv[1]) + "/../docs/python_api.md");
    fprintf(stderr, "Python passed\n");
    return 0;
}
