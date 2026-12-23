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

// High scores of firmware up to v0.4.0, NULL if the firmware now covers them
const uint32_t *readOldHighScores();

#endif
