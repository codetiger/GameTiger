#ifndef _GAME_TIGER_VIDEO_H
#define _GAME_TIGER_VIDEO_H

#include <stdint.h>

#include "engine/color.h"

// The format of videos, written by tools/video.py. Everything is little endian.
//
// The first sector is the header. Packets follow, one for each picture, and then the
// index: the position in the file of every keyInterval-th packet. Those have key
// pictures, which do not need the ones before them.
//
// A packet has a VideoPacket, its samples, and the picture. Its size is a multiple of
// 4. The samples are later parts of the sound than the picture, by audioLead samples,
// as that many are always waiting to be played.
//
// A picture has blocks of 4x4 pixels, from left to right and top to bottom. Each group
// of 8 blocks starts with 16 bits, 2 for each block with the first one in the lowest
// bits. They say how the block is stored:
//   0: as in the last picture
//   1: one color
//   2: two colors, and 16 bits that choose one for each pixel
//   3: two colors, and 32 bits that choose one of them or of two between them
// Colors have the 16 bits that the display takes. The first pixel is in the lowest bits.

#define VIDEO_MAGIC 0x44565447u // "GTVD"
#define VIDEO_VERSION 1
#define VIDEO_HEADER_SIZE 512
#define VIDEO_BLOCK 4
// The most that one row of blocks can take
#define VIDEO_MAX_ROW_SIZE ((320 / VIDEO_BLOCK) * 8 + 320 / VIDEO_BLOCK / 4)

struct VideoHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t width, height;
    uint16_t sampleRate, audioLead, keyInterval;
    uint32_t pictureTime; // In microseconds
    uint32_t pictureCount;
    uint32_t indexStart;
    uint32_t largestPacket;
};
static_assert(sizeof(VideoHeader) == 32);

struct VideoPacket {
    uint32_t size; // With this
    uint16_t sampleCount;
    uint16_t isKey;
};
static_assert(sizeof(VideoPacket) == 8);

// Draws one row of blocks to 4 rows of 320 pixels each. Returns the end of its data,
// which can be up to VIDEO_MAX_ROW_SIZE away.
const uint16_t *drawVideoRow(const uint16_t *data, Color *pixels);

#endif
