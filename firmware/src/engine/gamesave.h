#ifndef _GAME_TIGER_GAMESAVE_H
#define _GAME_TIGER_GAMESAVE_H

#include <stdint.h>

// Keeps the save memory of Game Boy games in the flash. Each game gets a slot
// with two copies. A save replaces the older one, so that the other one is still
// there if the power fails.

#define GAME_SAVE_MAX_SIZE (64 * 1024)
#define GAME_CLOCK_SIZE 5

// The clock is that of the cartridge, for games that have one. Loading returns
// false and changes nothing if there is no save of this size.
bool loadGameSave(uint32_t gameId, uint8_t *data, uint32_t size, uint8_t *clock);

// Stops everything for about 50 ms for each 4 KB that changed. Does nothing if
// the newest save is the same. Returns false if all slots are used by other
// games, or if the flash is broken.
// False if all space is used by other games
bool hasGameSaveSpace(uint32_t gameId);
bool storeGameSave(uint32_t gameId, const uint8_t *data, uint32_t size, const uint8_t *clock);

#endif
