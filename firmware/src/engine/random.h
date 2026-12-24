#ifndef _GAME_TIGER_RANDOM_H
#define _GAME_TIGER_RANDOM_H

#include <stdlib.h>
#include <utility>

// Random number from 0 to count - 1
inline int randomInt(int count) {
    return rand() % count;
}

// Puts the items of an array in a random order
template <class T, size_t N>
void shuffle(T (&items)[N]) {
    for (size_t i = N - 1; i > 0; i--)
        std::swap(items[i], items[randomInt(i + 1)]);
}

#endif
