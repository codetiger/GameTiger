#ifndef _GAME_TIGER_SCRIPTS_H
#define _GAME_TIGER_SCRIPTS_H

#include <stdint.h>

// The games in Python that are built into the console. To add one, also add its file to
// scripts.S and CMakeLists.txt, and an entry to registry.cpp.
extern "C" {
extern const uint8_t blocksScript[], blocksScriptEnd[];
extern const uint8_t gardenSnakeScript[], gardenSnakeScriptEnd[];
}

#endif
