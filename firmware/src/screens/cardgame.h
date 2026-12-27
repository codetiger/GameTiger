#ifndef _GAME_TIGER_CARDGAME_H
#define _GAME_TIGER_CARDGAME_H

#include <stdint.h>

#include "engine/romstore.h"
#include "engine/screen.h"

// A running game from the microSD card, such as one of an emulator
class CardGame : public Screen {
protected:
    using Screen::Screen;

public:
    // Saves the last changes. Returns false if that was not possible. Call it before
    // deleting the screen, to tell the player.
    virtual bool finishSave() = 0;
};

// Everything that the list of games needs to know about one kind of them. To add
// a kind, define one of these and give it an entry in registry.cpp.
struct CardGameKind {
    ScreenEnum id;
    const char *name;
    bool hasBuiltIn; // Also lists the games in registry.cpp
    const RomFormat *format; // With a fileName, this file starts without a list
    const char *noGames; // Shown if there are none on the card
    const char *notAGame; // Shown for a file with the right name but other contents
    const char *notSupported; // Shown if the check of the format returns NOT_SUPPORTED
    // The game does not own the rom, which stays in the flash. It has to copy the
    // path of its save.
    CardGame *(*create)(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, uint32_t size, const char *savePath);
    // For files that are not copied to the flash, but read while they play. It then
    // owns the open file. NULL for all others.
    CardGame *(*createFromFile)(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, FIL *file) = NULL;
    // For files that a separate program opens. This is where the program is, which is
    // copied instead of the file. NULL for all others.
    const RomFormat *program = NULL;
    const char *noProgram = NULL; // Shown if the program is not on the card
    CardGame *(*createProgram)(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *program, uint32_t size, uint32_t fileId) = NULL;
};

extern const CardGameKind doomGames;
extern const CardGameKind x86Disks;
extern const CardGameKind gameBoyGames;
extern const CardGameKind nesGames;
extern const CardGameKind pythonGames;
extern const CardGameKind videoFiles;

#endif
