#ifndef _GAME_TIGER_ROMSTORE_H
#define _GAME_TIGER_ROMSTORE_H

#include <stddef.h>
#include <stdint.h>

#include "fatfs/ff.h"

// Games on the microSD card. The console cannot run them from there, so it copies
// the chosen one to a slot in the flash, which holds one game of any format.

struct RomFormat;

struct RomEntry {
    char title[48];   // The name up to the first bracket, with characters the fonts have
    char details[32]; // The rest, such as the region
    uint16_t fileNumber; // Position in its folder
    uint8_t folder;
};

// The longest path of a file with the save of a game
#define SAVE_PATH_SIZE 280

// Finds games on the card, after openStorage.
// Returns how many of this format there are, which can be more than maxCount. Only
// counts them if entries is NULL.
int listRoms(const RomFormat &format, RomEntry *entries, int maxCount);

// Finds the levels that a game offers. Writes their names into the text, each with a
// zero at the end, and returns how many there are.
int readLevels(const RomFormat &format, const RomEntry &entry, char *text, int size, int maxCount);

class RomCopy {
public:
    enum Status { COPYING, READY, NOT_A_GAME, NOT_SUPPORTED, INCOMPLETE, TOO_LARGE, READ_ERROR, FLASH_ERROR };

    RomCopy(const RomFormat &format) : format(format) {}
    ~RomCopy() { this->close(); }
    // Returns READY if the flash already has this game, or COPYING
    Status open(const RomEntry &entry);
    // Opens a file that is not copied. Returns READY or what is wrong with it. The id
    // is the CRC-32 of its path.
    static Status openFile(const RomFormat &format, const RomEntry &entry, FIL &file, uint32_t *id = NULL);
    // Copies the next part. Takes up to about 0.2 seconds.
    Status step();
    // Where the save of the game belongs, valid after open
    const char *getSavePath() const { return this->savePath; }
    uint8_t getPercent() const { return this->size > 0 ? (uint64_t)this->done * 100 / this->size : 0; }
    void close();

    // Only valid after READY
    static const uint8_t *getRom();
    static uint32_t getRomSize();

private:
    const RomFormat &format;
    FIL file;
    bool isOpen = false;
    char savePath[SAVE_PATH_SIZE] = "";
    uint32_t fileId = 0, size = 0, done = 0;

    Status check(const RomEntry &entry);
    Status copyPart();
};

// What is different for each kind of game
struct RomFormat {
    const char *const *folders; // Where these games are, with a NULL at the end
    const char *const *extensions; // With the dot, and a NULL at the end
    // The save of a game has the name of its file with this ending. Each format
    // needs its own one, as games of two consoles can have the same name.
    const char *saveExtension;
    // Looks into a file that was just opened. Returns COPYING and how many bytes to
    // copy, or what is wrong with the file.
    RomCopy::Status (*check)(FIL &file, uint32_t &size);
    // A line at the start of the file can have this text, followed by the names of the
    // levels with commas between them. NULL if these games have no levels.
    const char *levelMark;
    // Only the file with this name, in any case. NULL for all with the extensions.
    const char *fileName = NULL;
};

#endif
