#ifndef _GAME_TIGER_PHYSICS_H
#define _GAME_TIGER_PHYSICS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Movement for games with platforms: bodies in a map of square cells. Does not need
// Python, so that the tests can use it on its own.

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float x, y, width, height; // In pixels, with x and y at the top left
    float vx, vy, gravity; // Pixels per second, and per second again
    bool drop; // Falls through platforms
    // What the last move ran into
    bool onGround, onCeiling;
    int8_t onWall; // -1 on the left, 1 on the right
} GtBody;

typedef struct {
    const uint8_t *cells; // Row by row
    int columns, rows, size;
    // One bit for each kind of cell. Cells of kind 0 are empty, and others are solid.
    uint32_t passable[8]; // Like empty ones
    uint32_t platforms[8]; // Only solid from above
} GtMap;

// Outside of the map, the left and right are solid, and the top and bottom are open
void gtMove(const GtMap *map, GtBody *body, int ms);
// Whether something can stand on the cell at this position
bool gtIsSolid(const GtMap *map, float x, float y);
bool gtTouches(const GtBody *a, const GtBody *b);

#ifdef __cplusplus
}
#endif

#endif
