#ifndef _GAME_TIGER_BATTERYSAVE_H
#define _GAME_TIGER_BATTERYSAVE_H

#include <stddef.h>
#include <stdint.h>

// Saves the memory of a cartridge that keeps it without power. It goes to the microSD
// card, or to the flash if the card fails.
class BatterySave {
private:
    char *path; // On the card
    uint8_t *data = NULL, *clock = NULL;
    uint32_t size = 0, gameId = 0;
    uint16_t quietTime = 0; // Since the last change
    uint16_t unsavedTime = 0;
    bool isFailed = false;

    bool loadFile();
    bool storeFile();
    void store();

public:
    BatterySave(const char *path);
    ~BatterySave();

    // Reads the save, if there is one, and keeps the addresses. The clock is NULL for
    // cartridges without one. Returns false if the card has a save that cannot be read.
    bool load(uint32_t gameId, uint8_t *data, uint32_t size, uint8_t *clock);
    // Call this in every frame. Saves a short time after the last change.
    void update(bool isChanged, uint16_t deltaTimeMS);
    // Saves the last changes, if there are any. Returns false if that was not possible.
    bool finish(bool isChanged);
    bool hasFailed() const { return this->isFailed; }
    // Call this before the memory is gone. Changes that are not saved are lost.
    void close();
};

#endif
