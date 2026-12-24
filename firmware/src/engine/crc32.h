#ifndef _GAME_TIGER_CRC32_H
#define _GAME_TIGER_CRC32_H

#include <stdint.h>

// To continue with more data, pass the result for the data before it
inline uint32_t crc32(const uint8_t *data, uint32_t size, uint32_t previous = 0) {
    uint32_t crc = ~previous;
    for (uint32_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
    }
    return ~crc;
}

#endif
