#ifndef _GAME_TIGER_SDCARD_H
#define _GAME_TIGER_SDCARD_H

#include <stdint.h>

#define SD_SECTOR_SIZE 512

// Finds and starts the card. Returns false if there is none. Call it again after
// the card was changed.
bool sdInit();
uint32_t sdGetSectorCount();
// These check the data with checksums, and return false if it is not correct
bool sdRead(uint32_t sector, uint8_t *data, uint32_t count);
bool sdWrite(uint32_t sector, const uint8_t *data, uint32_t count);

#endif
