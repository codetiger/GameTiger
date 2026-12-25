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
#include "../src/engine/image.cpp"
#undef HEADER_MAGIC
#include "../src/engine/romstore.cpp"
#include "../src/engine/sound.cpp"
#include "../src/engine/text.cpp"
#include "../src/engine/theme.cpp"
#include "../src/engine/tilemap.cpp"
#include "../src/screens/pythongames.cpp"
#include "../src/screens/pythonscreen.cpp"
#include "../src/screens/romlistscreen.cpp"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\nPython: line %d, %s\n", __FILE__, __LINE__, #condition, pyErrorLine, pyErrorLine > 0 ? pyError : ""); exit(1); } } while(0)

#include "gameflash.h"
#include "simcard.h"
#include "testsettings.h"
#include "testregistry.h"

// Replaces engine/common.cpp and drivers/keyboard.cpp. The time goes on with every
// question, so that endless scripts get stopped.
static uint32_t now;
static bool selectDown;
timetype getTime() { return now; }
uint16_t getTimeDiffMS(timetype start) { return ++now - start; }
static size_t freeMemory = 68 * 1024;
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
    std::string text(100000, 0);
    text.resize(fread(&text[0], 1, text.size(), file));
    fclose(file);
    return text;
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
    freeMemory = 68 * 1024;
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
        CHECK(screen.state == RomListScreen::LIST && screen.count == 2 && screen.selected == 0);
        CHECK(strcmp(screen.cardNote, "No SD card found") == 0);
        press(screen, KEY_RIGHT); // This game has no levels
        CHECK(screen.level == 1);
        press(screen, KEY_DOWN);
        for (int level : {2, 3, 3}) {
            press(screen, KEY_RIGHT);
            CHECK(screen.level == level);
        }
        show(screen, "list-nocard");
        press(screen, KEY_A);
        CHECK(openedScreen == TETRISSCREEN && openedOption == 3);
        CHECK(testSettings.lastGame == TETRISSCREEN && testSettings.lastOption == 3);
        press(screen, KEY_B);
        CHECK(openedScreen == PYTHONSCREEN);
    }
    formatCard();
    {
        // Comes back to the same game and level
        RomListScreen screen(pythonGames, onOpen, NULL, 0, 1);
        CHECK(screen.state == RomListScreen::LIST && screen.cardNote == NULL && screen.selected == 1 && screen.level == 3);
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
    const char *titles[] = {"2048", "Binary", "Empty", "Snake", "Tetris", "Tetris"};
    CHECK(screen.count == 6);
    for (int i = 0; i < 6; i++)
        CHECK(strcmp(screen.entries[i].title, titles[i]) == 0);
    // Not the script with the same name
    CHECK(screen.entries[screen.selected].folder == BUILT_IN && screen.level == 3);
    for (int i : {1, 2}) {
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
    screen.select(3);
    show(screen, "list");
    press(screen, KEY_A);
    CHECK(play(screen)->state == PythonScreen::PLAYING);
    press(screen, KEY_SELECT);
    screen.update(17);
    CHECK(screen.state == RomListScreen::LIST && screen.selected == 3);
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
    CHECK(last.state == RomListScreen::LIST && last.count == 5);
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
static void testExample(const std::string &examples, const char *name) {
    formatCard();
    Script script(readLocal(examples + "/" + name + ".py"));
    CHECK(script.screen.state == PythonScreen::PLAYING);
    show(script.screen, (std::string(name) + "-start").c_str());
    size_t mostMemory = 0;
    int rounds = 0;
    bool wasPlaying = false;
    for (int i = 0; i < 20000; i++) {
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
    CHECK(rounds > 3);
    fprintf(stderr, "%s: %d rounds, %zu bytes in use\n", name, rounds, mostMemory);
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
int main(int argc, char **argv) {
    CHECK(argc > 1);
    if(!freopen("/dev/null", "w", stdout))
        return 1;
    folder = argc > 2 ? argv[2] : "";
    formatCard();
    testErrors();
    testStop();
    testDrawing();
    testText();
    testRules();
    testEffects();
    testData();
    testLevels();
    testList(argv[1]);
    testExample(argv[1], "snake");
    testExample(argv[1], "catch");
    testLongSnake(argv[1]);
    testGuide(std::string(argv[1]) + "/../docs/python_api.md");
    fprintf(stderr, "Python passed\n");
    return 0;
}
