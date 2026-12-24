// Runs the storage for saves of Game Boy games on a computer, with simulated
// flash and power cuts.

#include <vector>

#include "engine/gamesave.h"
#include "gameflash.h"

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#define SMALL (8 * 1024)
#define SLOTS 8

static uint8_t noClock[GAME_CLOCK_SIZE];

static std::vector<uint8_t> makeSave(uint32_t size, uint32_t number) {
    std::vector<uint8_t> data(size);
    for (uint32_t i = 0; i < size; i++)
        data[i] = (number * 7919 + i) * 2654435761u >> 24;
    return data;
}

static bool holds(uint32_t gameId, const std::vector<uint8_t> &expected) {
    std::vector<uint8_t> data(expected.size());
    uint8_t clock[GAME_CLOCK_SIZE];
    return loadGameSave(gameId, data.data(), data.size(), clock) && data == expected;
}

static void clearFlash(int value) {
    for (uint8_t &byte : gameFlash)
        byte = value >= 0 ? value : rand();
}

static void testSaves() {
    // Older firmware can have left anything in this part of the flash
    for (int before : {0xff, 0x00, -1}) {
        clearFlash(before);
        uint8_t clock[GAME_CLOCK_SIZE] = {1, 2, 3, 4, 5}, read[GAME_CLOCK_SIZE] = {};
        std::vector<uint8_t> data = makeSave(SMALL, 1), untouched = data;
        CHECK(!loadGameSave(1, data.data(), SMALL, read) && data == untouched);

        for (uint32_t size : {SMALL, 32 * 1024, 64 * 1024})
            for (int i = 0; i < 5; i++) {
                std::vector<uint8_t> save = makeSave(size, i);
                CHECK(storeGameSave(size, save.data(), size, clock));
                CHECK(holds(size, save));
            }
        CHECK(loadGameSave(SMALL, data.data(), SMALL, read) && memcmp(read, clock, sizeof(clock)) == 0);
        CHECK(!loadGameSave(SMALL, data.data(), SMALL / 2, read)); // Not its size
    }
}

static void testSlots() {
    clearFlash(0xff);
    for (int round = 0; round < 3; round++)
        for (uint32_t game = 1; game <= SLOTS; game++)
            CHECK(storeGameSave(game, makeSave(SMALL, game * 10 + round).data(), SMALL, noClock));
    // One more game does not replace the save of another one
    CHECK(!storeGameSave(99, makeSave(SMALL, 99).data(), SMALL, noClock));
    // Unless one is deleted, also if the power fails while that happens
    for (int steps = 0; steps <= 2 * SAVE_SECTOR_SIZE; steps += 1000) {
        std::vector<uint8_t> flash(gameFlash, gameFlash + sizeof(gameFlash));
        stepsToPowerCut = steps;
        if(setjmp(powerCut) == 0)
            deleteGameSave(5);
        stepsToPowerCut = -1;
        std::vector<uint8_t> data(SMALL);
        uint8_t clock[GAME_CLOCK_SIZE];
        CHECK(!loadGameSave(5, data.data(), SMALL, clock) || data == makeSave(SMALL, 5 * 10 + 2));
        memcpy(gameFlash, flash.data(), flash.size());
    }
    deleteGameSave(5);
    deleteGameSave(1234);
    CHECK(storeGameSave(99, makeSave(SMALL, 99).data(), SMALL, noClock) && holds(99, makeSave(SMALL, 99)));
    CHECK(holds(4, makeSave(SMALL, 42)) && holds(6, makeSave(SMALL, 62)));
    deleteGameSave(99);
    CHECK(storeGameSave(5, makeSave(SMALL, 52).data(), SMALL, noClock));
    for (uint32_t game = 1; game <= SLOTS; game++)
        CHECK(holds(game, makeSave(SMALL, game * 10 + 2)));
}

static void testWear() {
    clearFlash(0xff);
    std::vector<uint8_t> save = makeSave(32 * 1024, 1);
    CHECK(storeGameSave(1, save.data(), save.size(), noClock) && storeGameSave(1, save.data(), save.size(), noClock));
    save[0]++;
    CHECK(storeGameSave(1, save.data(), save.size(), noClock));

    // The same data is not written again, and a change only erases its part
    gameErases = 0;
    CHECK(storeGameSave(1, save.data(), save.size(), noClock));
    CHECK(gameErases == 0);
    save[5000]++;
    CHECK(storeGameSave(1, save.data(), save.size(), noClock) && holds(1, save));
    CHECK(gameErases == 3); // Header, this change and the one before
}

static void testDamage() {
    // A damaged copy is not used
    clearFlash(0xff);
    std::vector<uint8_t> first = makeSave(SMALL, 1), second = makeSave(SMALL, 2);
    CHECK(storeGameSave(1, first.data(), SMALL, noClock) && storeGameSave(1, second.data(), SMALL, noClock));
    gameFlash[(17 + 1) * SAVE_SECTOR_SIZE + 100] ^= 4;
    CHECK(holds(1, first));
    CHECK(storeGameSave(1, second.data(), SMALL, noClock) && holds(1, second));
}

// Afterwards either the old or the new save must be there, and saving still works
static void testPowerCuts() {
    clearFlash(0xff);
    const uint32_t size = SMALL, total = size + 3 * SAVE_SECTOR_SIZE;
    static volatile uint32_t saved, saving;
    static volatile int cuts;
    CHECK(storeGameSave(1, makeSave(size, 0).data(), size, noClock));
    CHECK(storeGameSave(2, makeSave(size, 5).data(), size, noClock));
    static std::vector<uint8_t> save;
    for (saving = 1; saving <= 3000; saving = saving + 1) {
        save = makeSave(size, saving);
        stepsToPowerCut = rand() % 2 ? rand() % (total + 2 * SAVE_PAGE_SIZE) : -1;
        if(setjmp(powerCut) == 0) {
            CHECK(storeGameSave(1, save.data(), size, noClock));
            saved = saving;
        } else
            cuts = cuts + 1;
        stepsToPowerCut = -1;
        if(holds(1, makeSave(size, saving)))
            saved = saving;
        CHECK(holds(1, makeSave(size, saved)));
        CHECK(holds(2, makeSave(size, 5)));
    }
    CHECK(cuts > 500);
    printf("%d power cuts\n", cuts);
}

int main() {
    testSaves();
    testSlots();
    testWear();
    testDamage();
    testPowerCuts();
    printf("Game saves passed\n");
    return 0;
}
