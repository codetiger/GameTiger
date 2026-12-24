#ifndef _GAME_TIGER_CHECKSUM_H
#define _GAME_TIGER_CHECKSUM_H

#include <stdint.h>

// The same as crc32() in engine/crc32.h, but calculated by the DMA. Use it for
// large data such as saves. Not for interrupts, as the display uses the same
// checksum unit. Tests replace this.
uint32_t fastCrc32(const uint8_t *data, uint32_t size, uint32_t previous = 0);

#endif
