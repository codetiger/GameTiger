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
#include "../src/engine/framebuffer.cpp"
#include "../src/engine/game.cpp"
#include "../src/engine/image.cpp"
#undef HEADER_MAGIC
#include "../src/engine/romstore.cpp"
#include "../src/engine/sound.cpp"
#include "../src/engine/text.cpp"
#include "../src/engine/tilemap.cpp"
#include "../src/screens/pythonscreen.cpp"
#include "../src/screens/romlistscreen.cpp"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\nPython: line %d, %s\n", __FILE__, __LINE__, #condition, pyErrorLine, pyErrorLine > 0 ? pyError : ""); exit(1); } } while(0)

#include "gameflash.h"
#include "simcard.h"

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
    CHECK(menu == PYTHONSCREEN && option == 1);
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

    Script(const std::string &text, const char *savePath = "/saves/Test.py.sav")
        : source(text.begin(), text.end()), screen(onReturn, NULL, 1, source.data(), source.size(), savePath) { left = false; }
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
        {"text of error", "class E(Exception):\n    def __str__(self): return 1 // 0\nraise E()\n", 3, ""},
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

// From the list on the card, as a player does it
static void testList(const std::string &examples) {
    formatCard();
    {
        RomListScreen empty(pythonGames, onReturn, NULL, 0, 1);
        empty.draw(&display);
        CHECK(empty.state == RomListScreen::MESSAGE && strcmp(empty.message, "No games in the folder python") == 0);
    }
    writeFile("/python/Snake.py", readLocal(examples + "/snake.py"));
    writeFile("/python/Binary.py", std::string("a\0b", 3));
    writeFile("/python/Empty.py", "");
    writeFile("/python/notes.txt", "x");
    writeFile("/top.py", "x");
    RomListScreen screen(pythonGames, onReturn, NULL, 0, 1);
    CHECK(screen.count == 3);
    for (int i : {0, 1}) {
        screen.selected = i;
        screen.keyPressed(KEY_A);
        CHECK(screen.state == RomListScreen::MESSAGE && strcmp(screen.message, "This is not a Python script") == 0);
        screen.keyPressed(KEY_A);
    }
    auto start = [&] {
        screen.selected = 2;
        screen.keyPressed(KEY_A);
        for (int i = 0; screen.state == RomListScreen::COPYING && i < 100; i++)
            screen.update(17);
        CHECK(screen.state == RomListScreen::PLAYING);
        return static_cast<PythonScreen*>(screen.game);
    };
    CHECK(start()->state == PythonScreen::PLAYING);
    screen.keyPressed(KEY_SELECT);
    screen.update(17);
    CHECK(screen.state == RomListScreen::LIST);
    // The script was changed on a computer
    writeFile("/python/Snake.py", "x = 1\nx.y\n");
    CHECK(start()->state == PythonScreen::FAILED && pyErrorLine == 2);
    screen.keyPressed(KEY_A);
    screen.update(17);
    CHECK(screen.state == RomListScreen::LIST);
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
    script.press(KEY_A);
    script.run(2000);
    CHECK(script.screen.state == PythonScreen::PLAYING && script.screen.game->highScore() > 0);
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
    testRules();
    testList(argv[1]);
    testExample(argv[1], "snake");
    testExample(argv[1], "catch");
    testLongSnake(argv[1]);
    testGuide(std::string(argv[1]) + "/../docs/python_api.md");
    fprintf(stderr, "Python passed\n");
    return 0;
}
