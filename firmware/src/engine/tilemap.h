#ifndef _GAME_TIGER_TILEMAP_H
#define _GAME_TIGER_TILEMAP_H

#include <stdint.h>
#include <map>

#include "engine/image.h"

enum TileType {EMPTY, COLORFILL, SPRITE, ANIMATEDSPRITE};
enum TileCollisionType {HALLOW, NOPASS, ONEWAY};

struct TileInfo {
    uint16_t textureID;
    TileType type;
    TileCollisionType collisionType;
    Color color;
    Image *sprite;
    uint8_t numFrames;
    char *animationFrames;
};

class TileMap
{
private:
    uint8_t xCount, yCount;
    uint8_t tileWidth, tileHeight;
    uint16_t *tiles;
    std::map<uint16_t, TileInfo> tileInfoList;
    std::map<uint16_t, uint8_t> animationFrame;
public:
    uint16_t width, height;
    
    // Takes ownership of ts, which must be allocated with new[]
    TileMap(uint8_t xc, uint8_t yc, uint8_t tw, uint8_t th, uint16_t *ts);
    ~TileMap();
    TileMap(const TileMap&) = delete;
    TileMap& operator=(const TileMap&) = delete;
    void addTileInfo(uint16_t index, TileInfo tinfo);
    TileCollisionType getCollisionTile(uint16_t x, uint16_t y);
    void draw(Display *display, uint16_t screenx, uint16_t screeny);
    void update(uint16_t deltaTimeMS);
};

// Creates a map alternating between two colors. The caller owns the result.
TileMap *createCheckerboard(uint8_t xCount, uint8_t yCount, uint8_t tileWidth, uint8_t tileHeight, Color first, Color second);

#endif
