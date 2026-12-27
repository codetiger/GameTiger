#ifndef _GAME_TIGER_PROGRAM_H
#define _GAME_TIGER_PROGRAM_H

#include <stdint.h>

// Starts a separate program that is in the slot for games, see engine/applink.h.
// Tests replace this.

// Restarts the chip and runs the program. Its volume is 0 to 256.
// The id says which file it should open.
void startProgram(int volume, uint32_t fileId);

// Call this first in main. Does not return if the program was asked for. Returns
// true if one has just ended.
bool handleProgramNote();

#endif
