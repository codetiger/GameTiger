#ifndef _GAME_TIGER_SAVEFLASH_H
#define _GAME_TIGER_SAVEFLASH_H

#include <stdint.h>

// The area at the end of the flash that is reserved for saved data. Its size is
// set in CMakeLists.txt, which also keeps the firmware out of it.
#ifndef SAVE_AREA_SIZE
#error SAVE_AREA_SIZE is not defined
#endif

#define SAVE_PAGE_SIZE 256
#define SAVE_PAGES_PER_SECTOR 16
#define SAVE_PAGES (SAVE_AREA_SIZE / SAVE_PAGE_SIZE)

const uint8_t *readSavePage(int page);
// Both stop interrupts, and the other core if it runs: about 0.5 ms for a page
// and 50 ms for a sector
void writeSavePage(int page, const uint8_t *data);
void eraseSaveSector(int sector);

// The area in front of it holds the saves of Game Boy games
#define SAVE_SECTOR_SIZE (SAVE_PAGE_SIZE * SAVE_PAGES_PER_SECTOR)
#define GAME_SAVE_SECTORS (GAME_SAVE_AREA_SIZE / SAVE_SECTOR_SIZE)

const uint8_t *readGameSector(int sector);
void writeGamePage(int sector, int page, const uint8_t *data);
void eraseGameSector(int sector);

// High scores of firmware up to v0.4.0, NULL if the firmware now covers them
const uint32_t *readOldHighScores();

#endif
