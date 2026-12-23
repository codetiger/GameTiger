#include "engine/highscores.h"

#include <string.h>

#include "hardware/flash.h"
#include "hardware/sync.h"

#define HIGHSCORESIZE (FLASH_PAGE_SIZE/4)
#define FLASH_TARGET_OFFSET (1536 * 1024)

// The first two entries mark the data as valid
static uint32_t highscores[HIGHSCORESIZE];

static void writeHighScores() {
    highscores[0] = 64;highscores[1] = 128;
    uint32_t ints = save_and_disable_interrupts();
    flash_range_erase(FLASH_TARGET_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(FLASH_TARGET_OFFSET, (uint8_t*)highscores, FLASH_PAGE_SIZE);
    restore_interrupts (ints);
}

void loadHighScores() {
    memcpy(highscores, (const void *) (XIP_BASE + FLASH_TARGET_OFFSET), sizeof(highscores));
    if(highscores[0] != 64 || highscores[1] != 128)
        memset(highscores, 0, sizeof(highscores));
}

uint32_t getHighScore(uint8_t screenId) {
    return highscores[screenId];
}

void saveHighScore(uint8_t screenId, uint32_t highscore) {
    highscores[screenId] = highscore;
    writeHighScores();
}

void resetHighScores() {
    memset(highscores, 0, sizeof(highscores));
    writeHighScores();
}
