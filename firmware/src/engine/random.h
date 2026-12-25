#ifndef _GAME_TIGER_RANDOM_H
#define _GAME_TIGER_RANDOM_H

#include <stdlib.h>

// Random number from 0 to count - 1
inline int randomInt(int count) {
    return rand() % count;
}

#endif
