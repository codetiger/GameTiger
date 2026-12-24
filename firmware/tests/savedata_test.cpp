// Runs the save storage on a computer, with simulated flash and power cuts.
//
// Usage: savedata_test [seed]    (each seed cuts the power at other moments)
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/saveflash.h"
#include "engine/savedata.h"

#define SECTOR_SIZE (SAVE_PAGE_SIZE * SAVE_PAGES_PER_SECTOR)
#define CHECK(condition) do { if(!(condition)) { fprintf(stderr, "%s:%d failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

static uint8_t flash[SAVE_AREA_SIZE];
static uint32_t oldScores[64];
static int erases;
static long stepsToPowerCut = -1; // Flash bytes until the power fails, -1 for never
static jmp_buf powerCut;

// The number of the size bytes that are still changed before the power fails
static int powerFor(int size) {
    if(stepsToPowerCut < 0)
        return size;
    int done = stepsToPowerCut < size ? stepsToPowerCut : size;
    stepsToPowerCut -= done;
    return done;
}

const uint8_t *readSavePage(int page) {
    CHECK(page >= 0 && page < SAVE_PAGES);
    return &flash[page * SAVE_PAGE_SIZE];
}

void writeSavePage(int page, const uint8_t *data) {
    CHECK(page >= 0 && page < SAVE_PAGES);
    int done = powerFor(SAVE_PAGE_SIZE);
    for (int i = 0; i < done; i++)
        flash[page * SAVE_PAGE_SIZE + i] &= data[i];
    if(done < SAVE_PAGE_SIZE) {
        // The byte being written is only partly programmed
        flash[page * SAVE_PAGE_SIZE + done] &= data[done] | rand();
        longjmp(powerCut, 1);
    }
}

void eraseSaveSector(int sector) {
    CHECK(sector >= 0 && sector < SAVE_PAGES / SAVE_PAGES_PER_SECTOR);
    erases++;
    int done = powerFor(SECTOR_SIZE);
    // An interrupted erase leaves random bits in the whole sector
    for (int i = 0; i < SECTOR_SIZE; i++)
        flash[sector * SECTOR_SIZE + i] |= done == SECTOR_SIZE ? 0xff : rand();
    if(done < SECTOR_SIZE)
        longjmp(powerCut, 1);
}

const uint32_t *readOldHighScores() {
    return oldScores;
}

static void clearFlash() {
    memset(flash, 0xff, sizeof(flash));
    memset(oldScores, 0xff, sizeof(oldScores));
    stepsToPowerCut = -1;
}

static void setVolume(uint8_t volume) {
    Settings settings = getSettings();
    settings.volume = volume;
    saveSettings(settings);
}

static void testDefaults() {
    clearFlash();
    loadSaveData();
    CHECK(getSettings().volume == Settings().volume);
    CHECK(getHighScore(2) == 0);
    CHECK(getHighScore(255) == 0);
    CHECK(erases == 0);
}

static void testSaveAndReset() {
    clearFlash();
    loadSaveData();
    setVolume(3);
    saveHighScore(2, 21);
    saveHighScore(255, 1);
    loadSaveData();
    CHECK(getSettings().volume == 3);
    CHECK(getHighScore(2) == 21);

    resetHighScores();
    loadSaveData();
    CHECK(getHighScore(2) == 0);
    CHECK(getSettings().volume == 3);
}

static void testOldHighScores() {
    clearFlash();
    memset(oldScores, 0, sizeof(oldScores));
    oldScores[0] = 64;
    oldScores[1] = 128;
    oldScores[2] = 21;
    loadSaveData();
    CHECK(getHighScore(2) == 21);
    CHECK(getHighScore(0) == 0);

    // They must not come back after a reset
    resetHighScores();
    loadSaveData();
    CHECK(getHighScore(2) == 0);
}

static void testUnchangedDataIsNotWritten() {
    clearFlash();
    loadSaveData();
    saveHighScore(2, 5);
    uint8_t before[SAVE_AREA_SIZE];
    memcpy(before, flash, sizeof(flash));
    saveHighScore(2, 5);
    setVolume(getSettings().volume);
    CHECK(memcmp(before, flash, sizeof(flash)) == 0);
}

static void testWear() {
    clearFlash();
    loadSaveData();
    erases = 0;
    for (int i = 1; i <= SAVE_PAGES * 4; i++) {
        saveHighScore(2, i);
        loadSaveData();
        CHECK(getHighScore(2) == (uint32_t)i);
    }
    CHECK(erases == SAVE_PAGES * 4 / SAVE_PAGES_PER_SECTOR);
}

// A record written by firmware that knew fewer fields
static void testShorterRecord() {
    clearFlash();
    loadSaveData();
    saveHighScore(2, 9);
    setVolume(1);
    // Cut the settings off the newest record and correct its size and checksum
    uint8_t *page = &flash[SAVE_PAGE_SIZE];
    uint32_t size = 32 * 4, crc = 0xffffffff;
    memcpy(page + 12, &size, 4);
    for (uint32_t i = 8; i < 16 + size; i++) {
        crc ^= page[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
    }
    crc = ~crc;
    memcpy(page + 4, &crc, 4);
    loadSaveData();
    CHECK(getHighScore(2) == 9);
    CHECK(getSettings().volume == Settings().volume);
}

// Cuts the power at random moments. Afterwards either the old or the new value
// must be there, and saving must still work.
static void testPowerCuts() {
    const uint32_t SAVES = 50000;
    clearFlash();
    loadSaveData();
    static volatile uint32_t saved, saving;
    static volatile int cuts;
    saved = cuts = 0;
    for (saving = 1; saving <= SAVES; saving = saving + 1) {
        stepsToPowerCut = rand() % 3 == 0 ? rand() % (rand() % 2 ? SAVE_PAGE_SIZE : SECTOR_SIZE + SAVE_PAGE_SIZE) : -1;
        if(setjmp(powerCut) == 0) {
            saveHighScore(2, saving);
            saved = saving;
        } else
            cuts = cuts + 1;
        stepsToPowerCut = -1;
        if(cuts % 2 || saved != saving) {
            loadSaveData();
            CHECK(getHighScore(2) == saved || getHighScore(2) == saving);
            saved = getHighScore(2);
        }
    }
    CHECK(cuts > (int)SAVES / 20);
    fprintf(stderr, "%d power cuts\n", cuts);
}

int main(int argc, char *argv[]) {
    srand(argc > 1 ? atoi(argv[1]) : 1);
    testDefaults();
    testSaveAndReset();
    testOldHighScores();
    testUnchangedDataIsNotWritten();
    testWear();
    testShorterRecord();
    testPowerCuts();
    fprintf(stderr, "All save tests passed\n");
    return 0;
}
