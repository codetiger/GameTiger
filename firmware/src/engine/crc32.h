#ifndef _GAME_TIGER_CRC32_H
#define _GAME_TIGER_CRC32_H

#include <stdint.h>

inline uint32_t crc32(const uint8_t *data, uint32_t size) {
    uint32_t crc = 0xffffffff;
    for (uint32_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
    }
    return ~crc;
}

#endif
