#ifndef _GAME_TIGER_CARDSAVE_H
#define _GAME_TIGER_CARDSAVE_H

#include <stdint.h>

// Saves of Game Boy games on the microSD card, in the format of other emulators:
// the save memory, followed by the clock for cartridges that have one. Use this
// after openStorage.

#define CARD_SAVE_FOLDER "/saves"

enum CardSaveResult { CARD_SAVE_NONE, CARD_SAVE_LOADED, CARD_SAVE_ERROR };

// The clock is NULL for games without one
CardSaveResult loadCardSave(const char *path, uint8_t *data, uint32_t size, uint8_t *clock);
// If this fails or the power is cut, the file still has the old save, or
// finishCardSave writes the new one
bool storeCardSave(const char *path, const uint8_t *data, uint32_t size, const uint8_t *clock);
// Finishes a save that was interrupted. Call it after openStorage, and before a
// game starts, as it needs about 2 KB of memory.
bool finishCardSave();
// Renames the file, so that it is not replaced
bool keepOldCardSave(const char *path);

#endif
