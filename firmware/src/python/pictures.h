#ifndef _GAME_TIGER_PICTURES_H
#define _GAME_TIGER_PICTURES_H

#include <stdint.h>

// The pictures of a game in Python, made by tools/pictures.py. They stay in the flash.
// A file has this header, then the sheets, and then the colors and pixels of them.
// Positions count from the start of the header.

#define PICTURES_MAGIC 0x31505447 // "GTP1"

typedef struct {
    uint32_t magic, size, count;
} PicturesHeader;

// Frames of the same size, one after the other
typedef struct {
    char name[16]; // Padded with zeros
    uint16_t width, height;
    // The part of all frames that is not empty. Only this part is stored.
    uint16_t left, top, usedWidth, usedHeight;
    uint16_t frames, colorCount;
    // As the display needs them. The first one is transparent. There are 512 bytes from
    // here to the end of the file, so that no pixel can lead outside of it.
    uint32_t colors;
    uint32_t pixels; // One byte each, with the number of the color
} PictureSheet;

#endif
