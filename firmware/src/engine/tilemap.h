#ifndef _GAME_TIGER_TILEMAP_H
#define _GAME_TIGER_TILEMAP_H

#include <stdint.h>
#include <vector>

#include "engine/image.h"

enum TileType {EMPTY, COLORFILL, SPRITE};
enum TileCollisionType {HALLOW, NOPASS, ONEWAY};

struct TileInfo {
    Image *sprite = nullptr;
    uint16_t textureID = 0;
    Color color;
    TileType type = EMPTY;
    TileCollisionType collisionType = HALLOW;
};

class TileMap
{
private:
    uint8_t xCount, yCount;
    uint8_t tileWidth, tileHeight;
    uint16_t *tiles;
    std::vector<TileInfo> tileInfoList; // By the value in tiles
public:
    uint16_t width, height;
    
    // Takes ownership of ts, which must be allocated with new[]
    TileMap(uint8_t xc, uint8_t yc, uint8_t tw, uint8_t th, uint16_t *ts);
    ~TileMap();
    TileMap(const TileMap&) = delete;
    TileMap& operator=(const TileMap&) = delete;
    void addTileInfo(uint16_t index, const TileInfo &tinfo);
    // Everything outside of the map is solid
    TileCollisionType getCollisionTile(uint16_t x, uint16_t y);
    void draw(Display *display, uint16_t screenx, uint16_t screeny);
};

// Creates a map alternating between two colors. The caller owns the result.
TileMap *createCheckerboard(uint8_t xCount, uint8_t yCount, uint8_t tileWidth, uint8_t tileHeight, Color first, Color second);

#endif
