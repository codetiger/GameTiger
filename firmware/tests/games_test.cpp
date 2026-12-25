// Runs the games on a computer: checks the Game class and the rules of each
// game, and plays every game with random keys to find crashes and hangs.
//
// Usage: games_test [folder for screenshots]
//        games_test --part number count    Only a part of the tests, to run all
//                                          parts at the same time. 0 is the first.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <memory>
#include <string>
#include <vector>

// The tests look at the inside of the games
#define private public
#define protected public
#include "engine/theme.h"
#include "examplegame.h"
#include "screens/g2048screen.h"
#include "screens/minescreen.h"
#include "screens/pa2screen.h"
#include "screens/snakescreen.h"
#include "screens/tetrisscreen.h"
#include "screens/ticscreen.h"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#define FRAME_MS 17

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
    GameSetup setup = {SNAKESCREEN, [](int8_t, uint8_t) { exits++; }, [](uint32_t score) { saves++; savedScore = score; }, highScore, option};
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
    game->addScore(10);
    game->pause();
    CHECK(saves == 0);
    press(*game, KEY_START);
    game->addScore(5);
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
    game->addScore(3);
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
    auto example = createGame<ExampleGame>();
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
                CHECK(display.getPixel(x, y).value == THEME_HIGHLIGHT.value);
        if(folder != NULL)
            display.save((std::string(folder) + "/menu-" + test.name + ".ppm").c_str());
    }
}

static void testHelpers() {
    Grid<uint8_t, 4, 3> grid;
    grid.set(3, 2, 5);
    grid.set(4, 0, 9);
    grid.set(0, 3, 9);
    grid.set(-1, 1, 9);
    CHECK(grid.get(3, 2) == 5 && grid.count(9) == 0 && grid.count(0) == 11);
    CHECK(grid.get(4, 2) == 0 && grid.get(-1, 0, 7) == 7);

    int items[5] = {1, 2, 3, 4, 5}, positions[5] = {};
    for (int i = 0; i < 1000; i++) {
        shuffle(items);
        CHECK(items[0] + items[1] + items[2] + items[3] + items[4] == 15);
        for (int j = 0; j < 5; j++)
            positions[j] += items[j] == 5;
    }
    for (int count : positions)
        CHECK(count > 100);
}

static void testSnake() {
    auto game = createGame<SnakeScreen>();
    press(*game, KEY_A);
    // Two quick turns within a step must not turn the snake back into itself
    game->foodPos = Vec2(0, 0);
    press(*game, KEY_UP);
    press(*game, KEY_LEFT);
    game->onTick();
    CHECK(game->isPlaying() && game->snakeBlocks[0] == Vec2(15, 11));

    game->foodPos = Vec2(15, 10);
    game->onTick();
    CHECK(game->score() == 1 && game->snakeLength == 4 && !game->isOnSnake(game->foodPos, 4));

    game->foodPos = Vec2(0, 0);
    for (int i = 0; i < 10; i++)
        game->onTick();
    CHECK(game->isPlaying() && game->snakeBlocks[0] == Vec2(15, 0));
    game->onTick();
    CHECK(game->state == State::OVER && savedScore == 1);

    // Eat the last free cell
    game->start();
    game->snakeLength = 0;
    for (int y = 19; y >= 0; y--)
        for (int x = 0; x < 30; x++)
            game->snakeBlocks[game->snakeLength++] = Vec2(y % 2 ? x : 29 - x, y);
    for (int i = 0; i < 599; i++)
        game->snakeBlocks[i] = game->snakeBlocks[i+1];
    game->snakeLength = 599;
    game->foodPos = Vec2(0, 19);
    game->snakeDir = game->nextDir = KEY_LEFT;
    game->onTick();
    CHECK(game->snakeLength == 600 && game->state == State::OVER && std::string(game->endText) == "You won");
}

static void testTetris() {
    // No position on the board lets a block leave it by turning
    for (int type = 1; type <= totalBlockTypes; type++)
        for (int turns = 0; turns < 4; turns++)
            for (int y = 0; y < 20; y++)
                for (int x = -3; x < 12; x++) {
                    static std::unique_ptr<TetrisScreen> game = createGame<TetrisScreen>();
                    game->state = State::PLAYING;
                    game->board.fill(0);
                    Block block((BLOCKTYPE)type);
                    for (int i = 0; i < turns; i++)
                        block.rotate();
                    if(!game->canPlace(block, x, y))
                        continue;
                    game->currentBlock = block;
                    game->currentBlockX = x;
                    game->currentBlockY = y;
                    press(*game, KEY_A);
                    game->placeBlock();
                    CHECK(game->board.count(0) == 12 * 20 - 4);
                }

    // Two full rows are removed, and the rest moves down
    auto game = createGame<TetrisScreen>();
    press(*game, KEY_A);
    for (int x = 0; x < 12; x++)
        for (int y = 18; y < 20; y++)
            game->board.set(x, y, x == 0 ? 0 : 1);
    game->board.set(5, 17, 3);
    game->currentBlock = Block(I_BLOCK);
    game->currentBlockX = 0;
    game->currentBlockY = 16;
    game->placeBlock();
    CHECK(game->score() == 4 && game->board.count(0) == 12 * 20 - 3);
    CHECK(game->board.get(5, 19) == 3 && game->board.get(0, 19) == I_BLOCK && game->board.get(0, 18) == I_BLOCK);
}

static void test2048() {
    struct { uint8_t before[4], after[4]; uint32_t score; } lines[] = {
        {{1, 1, 1, 1}, {2, 2, 0, 0}, 8},
        {{1, 1, 2, 0}, {2, 2, 0, 0}, 4},
        {{0, 1, 0, 1}, {2, 0, 0, 0}, 4},
        {{2, 1, 1, 1}, {2, 2, 1, 0}, 4},
        {{1, 2, 3, 4}, {1, 2, 3, 4}, 0},
        {{0, 0, 0, 3}, {3, 0, 0, 0}, 0},
    };
    auto game = createGame<G2048Screen>();
    for (auto &line : lines) {
        // Along the top, right, bottom and left side of the board
        const int starts[4][4] = {{0, 0, 1, 0}, {3, 0, 0, 1}, {3, 3, -1, 0}, {0, 3, 0, -1}};
        for (auto &s : starts) {
            game->board.fill(0);
            game->setScore(0);
            for (int i = 0; i < 4; i++)
                game->board.set(s[0] + i*s[2], s[1] + i*s[3], line.before[i]);
            game->slideLine(s[0], s[1], s[2], s[3]);
            for (int i = 0; i < 4; i++)
                CHECK(game->board.get(s[0] + i*s[2], s[1] + i*s[3]) == line.after[i]);
            CHECK(game->score() == line.score);
        }
    }
}

static void testMinesweeper() {
    for (int option = 1; option <= 3; option++)
        for (int round = 0; round < 200; round++) {
            auto game = createGame<MineScreen>(option);
            game->selectedX = randomInt(20);
            game->selectedY = randomInt(15);
            press(*game, KEY_A);
            CHECK(game->isPlaying() && game->board.count(MineScreen::MINE) == 15 * option);
            // Open everything else
            for (int y = 0; y < 15; y++)
                for (int x = 0; x < 20; x++) {
                    if(!game->isPlaying() || game->board.get(x, y) == MineScreen::MINE)
                        continue;
                    game->selectedX = x;
                    game->selectedY = y;
                    press(*game, KEY_A);
                }
            CHECK(game->state == State::OVER && std::string(game->endText) == "You won");
        }
    // The largest empty area
    auto game = createGame<MineScreen>(0);
    press(*game, KEY_A);
    CHECK(game->state == State::OVER);
}

// No two blocks look the same
static void testTetrisColors() {
    auto game = createGame<TetrisScreen>();
    for (int i = 0; i <= totalBlockTypes; i++)
        for (int j = 0; j < i; j++)
            CHECK(game->blockColors[i].value != game->blockColors[j].value);
}

static void testNinjaFrog() {
    for (int option = 1; option <= 2; option++) {
        auto game = createGame<PixelAdventureScreen>(option);
        // A level can be drawn right after it was loaded, also when trying again
        for (int round = 0; round < 2; round++) {
            Hero &hero = game->level->hero;
            CHECK(hero.prevX == hero.x && hero.prevY == hero.y);
            for (GameItem &item : game->level->gameItems)
                CHECK(item.prevX == item.x && item.prevY == item.y);
            game->draw(&display);
            wait(*game, 500);
            game->start();
        }

        // Everything outside of the map is solid
        TileMap *map = game->level->gameLayer;
        CHECK(map->getCollisionTile(-1, 50) == NOPASS && map->getCollisionTile(map->width, 50) == NOPASS);
        CHECK(map->getCollisionTile(50, -1) == NOPASS && map->getCollisionTile(50, map->height) == NOPASS);

        // Holding Up jumps only once
        wait(*game, 1000);
        Hero &hero = game->level->hero;
        CHECK(hero.state == STANDING);
        game->keyPressed(KEY_UP);
        CHECK(hero.state == JUMPING);
        for (int i = 0; i < 100; i++) {
            game->update(FRAME_MS);
            game->keyDown(KEY_UP);
            CHECK(hero.state != DOUBLEJUMPING);
        }
    }
}

// Looks at all moves, unlike the game, which leaves out those that cannot matter
static int searchAll(TicScreen &game, int depth, bool isAI) {
    if(game.board.getWinner() != E_TIC)
        return isAI ? -1 : 1;
    if(depth == game.maxDepth || game.board.isFull())
        return 0;
    int best = isAI ? -2 : 2;
    for (TICTYPE &cell : game.board.cells) {
        if(cell != E_TIC)
            continue;
        cell = isAI ? X_TIC : O_TIC;
        int score = searchAll(game, depth + 1, !isAI);
        cell = E_TIC;
        best = isAI ? std::max(best, score) : std::min(best, score);
    }
    return best;
}

// The computer picks the first of the best moves
static void testTicTacToeMoves() {
    for (int round = 0; round < 300; round++) {
        auto game = createGame<TicScreen>(1 + round % 3);
        int moves = 1 + randomInt(8);
        for (int i = 0; i < moves; i++) {
            int index;
            do
                index = randomInt(9);
            while(game->board.cells[index] != E_TIC);
            game->board.cells[index] = i % 2 ? X_TIC : O_TIC;
        }
        if(game->board.getWinner() != E_TIC)
            continue;
        int bestScore = -2, bestIndex = 0;
        for (uint8_t index : game->pInd) {
            if(game->board.cells[index] != E_TIC)
                continue;
            game->board.cells[index] = X_TIC;
            int score = searchAll(*game, 1, false);
            game->board.cells[index] = E_TIC;
            if(score > bestScore) {
                bestScore = score;
                bestIndex = index;
            }
        }
        CHECK(game->bestMove() == bestIndex);
    }
}

// The computer never loses on the highest difficulty
static void testTicTacToe() {
    std::map<std::string, int> results;
    for (int round = 0; round < 40; round++) {
        auto game = createGame<TicScreen>(3);
        while(game->isPlaying()) {
            game->sx = randomInt(3);
            game->sy = randomInt(3);
            press(*game, KEY_A);
            game->update(FRAME_MS);
        }
        results[game->endText]++;
    }
    CHECK(results["You won"] == 0 && results["Computer won"] > 0);
}

static int part = 0, partCount = 1, sessions = 0;

// Presses random keys. Memory errors and hangs stop the test.
template <class T>
static void playRandomly(const char *name, uint8_t option, int minutes) {
    if(sessions++ % partCount != part)
        return;
    auto game = createGame<T>(option);
    int rounds = 0, repeatTime = 0, nextKey = 0;
    int held = -1;
    State last = game->state;
    for (int frame = 0; frame < minutes * 60000 / FRAME_MS; frame++) {
        now += FRAME_MS;
        game->update(FRAME_MS);
        repeatTime += FRAME_MS;
        if(--nextKey <= 0) {
            nextKey = 3 + randomInt(20);
            if(held >= 0)
                game->keyReleased(held);
            // Mostly arrows and A
            held = randomInt(10) == 0 ? randomInt(KEY_SELECT) : randomInt(KEY_B);
            game->keyPressed(held);
        } else if(held >= 0 && repeatTime >= KEY_REPEAT_MS) {
            repeatTime -= KEY_REPEAT_MS;
            game->keyDown(held);
        }
        if(frame % 10 == 0)
            game->draw(&display);
        if(game->state == State::OVER && last != State::OVER)
            rounds++;
        last = game->state;
    }
    printf("%s %d: %d rounds, best score %u\n", name, option, rounds, (unsigned)game->highScore());
}

template <class T>
static void saveScreenshots(const std::string &folder, const char *name, uint8_t option = 1) {
    auto save = [&](Game &game, const char *part) {
        game.draw(&display);
        display.save((folder + "/" + name + "-" + part + ".ppm").c_str());
    };
    auto game = createGame<T>(option, 12);
    save(*game, "1-start");
    if(!game->isPlaying())
        press(*game, KEY_A);
    for (int i = 0; i < 300 && game->isPlaying(); i++) {
        if(i % 15 == 0)
            press(*game, randomInt(KEY_B));
        game->update(FRAME_MS);
    }
    save(*game, "2-playing");
    game->pause();
    save(*game, "3-paused");
    if(!game->isPlaying())
        game->start();
    game->addScore(20);
    game->gameOver();
    wait(*game, 1000);
    save(*game, "4-end");
}

int main(int argc, char *argv[]) {
    srand(1);
    if(argc == 4 && strcmp(argv[1], "--part") == 0) {
        part = atoi(argv[2]);
        partCount = atoi(argv[3]);
        CHECK(partCount > 0 && part >= 0 && part < partCount);
    } else if(argc > 1) {
        testMenus(argv[1]);
        saveScreenshots<ExampleGame>(argv[1], "example");
        saveScreenshots<SnakeScreen>(argv[1], "snake");
        saveScreenshots<G2048Screen>(argv[1], "2048");
        saveScreenshots<TetrisScreen>(argv[1], "tetris");
        saveScreenshots<MineScreen>(argv[1], "minesweeper");
        saveScreenshots<TicScreen>(argv[1], "tictactoe");
        saveScreenshots<PixelAdventureScreen>(argv[1], "ninjafrog");
        return 0;
    }

    if(part == 0) {
        testHelpers();
        testGameClass();
        testMenus(NULL);
        testSnake();
        testTetris();
        test2048();
        testMinesweeper();
        testTicTacToe();
        testTicTacToeMoves();
        testTetrisColors();
        testNinjaFrog();
        printf("Rules passed\n");
    }

    playRandomly<ExampleGame>("Example", 1, 10);
    playRandomly<SnakeScreen>("Snake", 1, 10);
    playRandomly<G2048Screen>("2048", 1, 10);
    for (int option = 1; option <= 3; option++) {
        playRandomly<TetrisScreen>("Tetris", option, 10);
        playRandomly<MineScreen>("Minesweeper", option, 10);
        playRandomly<TicScreen>("Tic Tac Toe", option, 10);
    }
    for (int option = 1; option <= 2; option++)
        playRandomly<PixelAdventureScreen>("Ninja Frog", option, 10);
    printf("Games part %d of %d passed\n", part + 1, partCount);
    return 0;
}
