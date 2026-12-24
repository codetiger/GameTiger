#pragma once

// Stands in for the flash that holds the saves of Game Boy games. The power can
// fail while it is changed.

#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/saveflash.h"

static uint8_t gameFlash[GAME_SAVE_AREA_SIZE];
static int gameErases;
static long stepsToPowerCut = -1; // Bytes until the power fails, -1 for never
static jmp_buf powerCut;

static void checkFlash(bool ok) {
    if(!ok) {
        printf("Access outside of the flash\n");
        abort();
    }
}

// The number of the size bytes that are still changed before the power fails
static int powerFor(int size) {
    if(stepsToPowerCut < 0)
        return size;
    int done = stepsToPowerCut < size ? stepsToPowerCut : size;
    stepsToPowerCut -= done;
    return done;
}

const uint8_t *readGameSector(int sector) {
    checkFlash(sector >= 0 && sector < (int)GAME_SAVE_SECTORS);
    return &gameFlash[sector * SAVE_SECTOR_SIZE];
}

void writeGamePage(int sector, int page, const uint8_t *data) {
    checkFlash(sector >= 0 && sector < (int)GAME_SAVE_SECTORS && page >= 0 && page < SAVE_PAGES_PER_SECTOR);
    uint8_t *flash = &gameFlash[sector * SAVE_SECTOR_SIZE + page * SAVE_PAGE_SIZE];
    int done = powerFor(SAVE_PAGE_SIZE);
    for (int i = 0; i < done; i++)
        flash[i] &= data[i];
    if(done < SAVE_PAGE_SIZE) {
        flash[done] &= data[done] | rand(); // Only partly programmed
        longjmp(powerCut, 1);
    }
}

void eraseGameSector(int sector) {
    checkFlash(sector >= 0 && sector < (int)GAME_SAVE_SECTORS);
    gameErases++;
    int done = powerFor(SAVE_SECTOR_SIZE);
    // An interrupted erase leaves random bits in the whole sector
    for (int i = 0; i < SAVE_SECTOR_SIZE; i++)
        gameFlash[sector * SAVE_SECTOR_SIZE + i] |= done == SAVE_SECTOR_SIZE ? 0xff : rand();
    if(done < SAVE_SECTOR_SIZE)
        longjmp(powerCut, 1);
}
