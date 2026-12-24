#ifndef _GAME_TIGER_ROMSTORE_H
#define _GAME_TIGER_ROMSTORE_H

#include <stdint.h>

#include "fatfs/ff.h"

// Game Boy games on the microSD card. The console cannot run them from there, so
// it copies the chosen one to the flash.

struct RomEntry {
    char title[48];   // The name up to the first bracket, with letters the font has
    char details[32]; // The rest, such as the region
    uint16_t fileNumber; // Position in its folder
    uint8_t folder;
};

// The longest path of a file with the save of a game
#define SAVE_PATH_SIZE 280

// Finds games in the folder "roms" and at the top of the card, after openStorage.
// Returns how many there are, which can be more than maxCount. Only counts them if
// entries is NULL.
int listRoms(RomEntry *entries, int maxCount);

class RomCopy {
public:
    enum Status { COPYING, READY, NOT_A_GAME, INCOMPLETE, TOO_LARGE, READ_ERROR, FLASH_ERROR };

    ~RomCopy() { this->close(); }
    // Returns READY if the flash already has this game, or COPYING
    Status open(const RomEntry &entry);
    // Copies the next part. Takes up to about 0.2 seconds.
    Status step();
    // Where the save of the game belongs, valid after open
    const char *getSavePath() const { return this->savePath; }
    uint8_t getPercent() const { return this->size > 0 ? (uint64_t)this->done * 100 / this->size : 0; }
    void close();

    // Only valid after READY
    static const uint8_t *getRom();

private:
    FIL file;
    bool isOpen = false;
    char savePath[SAVE_PATH_SIZE] = "";
    uint32_t fileId = 0, size = 0, done = 0;

    Status check(const RomEntry &entry);
    Status copyPart();
};

#endif
