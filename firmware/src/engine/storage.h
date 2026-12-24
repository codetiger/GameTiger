#ifndef _GAME_TIGER_STORAGE_H
#define _GAME_TIGER_STORAGE_H

#include <stdint.h>

// Files on the microSD card. After openStorage returned STORAGE_READY, use the
// functions of FatFs (f_open and others, in fatfs/ff.h).

enum StorageStatus { STORAGE_NO_CARD, STORAGE_UNKNOWN_FORMAT, STORAGE_ERROR, STORAGE_READY };

// Looks for a card, also after it was changed. Takes up to about a second.
StorageStatus openStorage();
// The size of the card in units of 100 MB, as printed on it: 320 for 32 GB
uint32_t getStorageSize();

#endif
