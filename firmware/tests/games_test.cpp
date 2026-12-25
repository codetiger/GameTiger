// Checks the Game class: rounds, keys, scores and menus. The games themselves are
// tested in python_test.cpp.
//
// Usage: games_test [folder for screenshots]

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <memory>
#include <string>
#include <vector>

// The tests look at the inside of the class
#define private public
#define protected public
#include "engine/game.h"
#include "engine/theme.h"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

using State = Game::State;

// Replaces engine/common.cpp
static timetype now = 0;
timetype getTime() { return now; }
uint16_t getTimeDiffMS(timetype start) { return now - start; }

static Display display;
static int exits, saves;
static uint32_t savedScore;

template <class T>
static std::unique_ptr<T> createGame(uint8_t option = 1, uint32_t highScore = 0) {
    exits = saves = savedScore = 0;
    GameSetup setup = {PYTHONSCREEN, [](int8_t, uint8_t) { exits++; }, [](uint32_t score) { saves++; savedScore = score; }, highScore, option};
    std::unique_ptr<T> game(new T(setup));
    game->begin();
    return game;
}

static void press(Game &game, uint8_t key) {
    game.keyPressed(key);
    game.keyReleased(key);
}

static void wait(Game &game, int ms) {
    for (; ms > 0; ms -= 10)
        game.update(10);
}

// Counts the calls to its functions
class CountingGame : public Game {
public:
    using Game::Game;
    int starts = 0, ticks = 0, keys = 0, held = 0, released = 0;
    void onStart() override { this->starts++; }
    void onDraw(Display *) override {}
    void onTick() override { this->ticks++; }
    void onKey(uint8_t) override { this->keys++; }
    void onKeyHeld(uint8_t) override { this->held++; }
    void onKeyReleased(uint8_t) override { this->released++; }
};

class WaitingGame : public CountingGame {
public:
    using CountingGame::CountingGame;
    void onStart() override { this->waitForStart(); }
};

static void testGameClass() {
    auto game = createGame<CountingGame>(1, 10);
    game->setTickTime(50);
    wait(*game, 1000);
    CHECK(game->ticks == 20);
    // A very long frame does not make the game jump
    game->update(5000);
    CHECK(game->ticks == 22);

    // Nothing moves during a pause, and keys only work the menu
    press(*game, KEY_LEFT);
    CHECK(game->keys == 1 && game->released == 1);
    game->keyPressed(KEY_RIGHT);
    press(*game, KEY_START);
    CHECK(game->state == State::PAUSED);
    wait(*game, 1000);
    game->keyDown(KEY_RIGHT);
    press(*game, KEY_LEFT);
    CHECK(game->ticks == 22 && game->keys == 2 && game->held == 0);
    // The game hears about a key that is released during the pause
    game->keyReleased(KEY_RIGHT);
    CHECK(game->released == 2 && !game->isHeld(KEY_RIGHT));
    // The key that ends the pause does not reach the game
    game->keyPressed(KEY_A);
    CHECK(game->state == State::PLAYING);
    game->keyDown(KEY_A);
    game->keyReleased(KEY_A);
    CHECK(game->keys == 2 && game->held == 0 && game->released == 2);

    // A held key repeats at once, or at the rate that was set
    game->keyPressed(KEY_UP);
    for (int i = 0; i < 10; i++)
        game->keyDown(KEY_UP);
    CHECK(game->held == 10);
    game->keyReleased(KEY_UP);
    game->setKeyRepeat(240, 72);
    game->held = 0;
    game->keyPressed(KEY_UP);
    for (int i = 1; i <= 30; i++) {
        game->keyDown(KEY_UP);
        CHECK(game->held == (i < 10 ? 0 : 1 + (i - 10) / 3));
    }
    game->keyReleased(KEY_UP);

    // Only a better score is saved, and only once
    game->setScore(game->score() + 10);
    game->pause();
    CHECK(saves == 0);
    press(*game, KEY_START);
    game->setScore(game->score() + 5);
    CHECK(game->highScore() == 15);
    game->gameOver();
    game->gameOver();
    CHECK(saves == 1 && savedScore == 15);

    // Keys are ignored right after the end
    press(*game, KEY_A);
    press(*game, KEY_B);
    CHECK(game->state == State::OVER && exits == 0);
    wait(*game, 1000);
    press(*game, KEY_A);
    CHECK(game->isPlaying() && game->starts == 2 && game->score() == 0 && game->highScore() == 15);

    press(*game, KEY_SELECT);
    CHECK(exits == 1);

    // The menu of a pause: B continues, and the choices do what they say
    game->pause();
    press(*game, KEY_B);
    CHECK(game->isPlaying() && exits == 1 && game->starts == 2);
    game->setScore(game->score() + 3);
    game->pause();
    press(*game, KEY_UP);
    press(*game, KEY_A);
    CHECK(game->isPlaying() && game->score() == 3);
    game->pause();
    CHECK(game->choice == 0);
    press(*game, KEY_DOWN);
    press(*game, KEY_A);
    CHECK(game->isPlaying() && game->starts == 3 && game->score() == 0);
    game->pause();
    for (int i = 0; i < 5; i++)
        press(*game, KEY_DOWN);
    press(*game, KEY_START); // Always continues
    CHECK(game->isPlaying() && exits == 1 && game->starts == 3);
    game->pause();
    for (int i = 0; i < 5; i++)
        press(*game, KEY_DOWN);
    press(*game, KEY_A);
    CHECK(exits == 2);

    // The menu after the end
    for (uint8_t key : {KEY_A, KEY_B}) {
        auto other = createGame<CountingGame>();
        other->gameOver();
        wait(*other, 1000);
        if(key == KEY_A)
            press(*other, KEY_DOWN);
        press(*other, key);
        CHECK(exits == 1 && other->starts == 1);
    }

    // The first round can wait for the player, the next ones start at once
    auto example = createGame<WaitingGame>();
    CHECK(example->state == State::READY);
    press(*example, KEY_A);
    CHECK(example->isPlaying());
    example->gameOver();
    wait(*example, 1000);
    press(*example, KEY_A);
    CHECK(example->isPlaying());
}

// Everything stays inside of the panel, whatever the game shows
static void testMenus(const char *folder) {
    struct { const char *name, *text; uint32_t score, best; bool isPaused; } tests[] = {
        {"pause", "", 12, 30, true}, {"pause-noscore", "", 0, 0, true}, {"over", "Game Over", 12, 30, false},
        {"over-best", "You won", 12480, 9120, false}, {"over-noscore", "Computer won", 0, 0, false},
        {"over-long", "The end The end The end The end", 4294967295u, 0, false},
        {"over-wide", "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW", 1, 4294967295u, false}, {"over-empty", "", 5, 5, false},
    };
    for (auto &test : tests) {
        auto game = createGame<CountingGame>(1, test.best);
        game->setScore(test.score);
        if(test.isPaused)
            game->pause();
        else
            game->gameOver(test.text);
        wait(*game, 1000);
        display.clear(BLACKCOLOR);
        game->draw(&display);
        int left = DISPLAY_WIDTH, right = -1, top = DISPLAY_HEIGHT, bottom = -1;
        for (int y = 0; y < DISPLAY_HEIGHT; y++)
            for (int x = 0; x < DISPLAY_WIDTH; x++)
                if(display.getPixel(x, y).value != BLACKCOLOR.value) {
                    left = std::min(left, x), right = std::max(right, x);
                    top = std::min(top, y), bottom = std::max(bottom, y);
                }
        CHECK(left == 42 && right == 277 && top > 10 && bottom < DISPLAY_HEIGHT - 10);
        // Nothing covers the outline
        for (int y = top + 10; y <= bottom - 10; y++)
            for (int x : {left, right})
                CHECK(display.getPixel(x, y).value == THEME_OUTLINE.value);
        if(folder != NULL)
            display.save((std::string(folder) + "/menu-" + test.name + ".ppm").c_str());
    }
}

int main(int argc, char *argv[]) {
    testGameClass();
    testMenus(argc > 1 ? argv[1] : NULL);
    printf("Game class passed\n");
    return 0;
}
