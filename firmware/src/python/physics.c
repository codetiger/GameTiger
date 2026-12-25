#include "physics.h"

#include <math.h>

// Positions next to a cell are not always exact
#define TOLERANCE 0.01f
// Longer frames are shortened, so that bodies do not jump
#define MAX_MS 50

typedef enum { EMPTY, PLATFORM, SOLID } Kind;

static bool hasBit(const uint32_t *bits, uint8_t kind) {
    return bits[kind / 32] >> (kind % 32) & 1;
}

static Kind getKind(const GtMap *map, int column, int row) {
    if(column < 0 || column >= map->columns)
        return SOLID;
    if(row < 0 || row >= map->rows)
        return EMPTY;
    const uint8_t cell = map->cells[row * map->columns + column];
    if(cell == 0 || hasBit(map->passable, cell))
        return EMPTY;
    return hasBit(map->platforms, cell) ? PLATFORM : SOLID;
}

static int getCell(const GtMap *map, float position) {
    if(!(position > -100000 && position < 100000)) // Not a sensible position
        return -1;
    return (int)floorf(position / map->size);
}

static void moveX(const GtMap *map, GtBody *body, float distance) {
    body->x += distance;
    const bool isRight = distance > 0;
    const int column = getCell(map, isRight ? body->x + body->width - TOLERANCE : body->x + TOLERANCE);
    const int last = getCell(map, body->y + body->height - TOLERANCE);
    for (int row = getCell(map, body->y + TOLERANCE); row <= last; row++)
        if(getKind(map, column, row) == SOLID) {
            body->x = isRight ? column * map->size - body->width : (column + 1) * map->size;
            body->vx = 0;
            body->onWall = isRight ? 1 : -1;
            return;
        }
}

static void moveY(const GtMap *map, GtBody *body, float distance) {
    const float bottom = body->y + body->height;
    body->y += distance;
    const bool isDown = distance > 0;
    const int row = getCell(map, isDown ? body->y + body->height - TOLERANCE : body->y + TOLERANCE);
    const int last = getCell(map, body->x + body->width - TOLERANCE);
    for (int column = getCell(map, body->x + TOLERANCE); column <= last; column++) {
        const Kind kind = getKind(map, column, row);
        if(kind == EMPTY || (kind == PLATFORM && (!isDown || body->drop || bottom > row * map->size + 2 * TOLERANCE)))
            continue;
        body->y = isDown ? row * map->size - body->height : (row + 1) * map->size;
        body->vy = 0;
        if(isDown)
            body->onGround = true;
        else
            body->onCeiling = true;
        return;
    }
}

void gtMove(const GtMap *map, GtBody *body, int ms) {
    const float time = (ms < 0 ? 0 : ms > MAX_MS ? MAX_MS : ms) / 1000.0f;
    body->onGround = body->onCeiling = false;
    body->onWall = 0;
    // With the speed in the middle of this time, jumps have the same height at any frame rate
    const float speedY = body->vy + body->gravity * time / 2;
    body->vy += body->gravity * time;
    float x = body->vx * time, y = speedY * time;
    // In parts that are shorter than a cell, so that nothing passes through one
    const float longest = fmaxf(fabsf(x), fabsf(y));
    int parts = (int)(longest / (map->size - 1)) + 1;
    if(!(longest < 1000)) // Not a sensible speed
        return;
    x /= parts;
    y /= parts;
    for (; parts > 0; parts--) {
        if(x != 0)
            moveX(map, body, x);
        if(y != 0)
            moveY(map, body, y);
        if(body->onWall != 0)
            x = 0;
        if(body->onGround || body->onCeiling)
            y = 0;
    }
}

bool gtIsSolid(const GtMap *map, float x, float y) {
    return getKind(map, getCell(map, x), getCell(map, y)) != EMPTY;
}

bool gtTouches(const GtBody *a, const GtBody *b) {
    return a->x < b->x + b->width && b->x < a->x + a->width && a->y < b->y + b->height && b->y < a->y + a->height;
}
