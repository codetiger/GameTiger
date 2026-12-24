#pragma once

// Stands in for the checksum unit of the DMA

#include "engine/crc32.h"

inline uint32_t fastCrc32(const uint8_t *data, uint32_t size, uint32_t previous = 0) { return crc32(data, size, previous); }
