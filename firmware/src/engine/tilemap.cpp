#include "engine/tilemap.h"

#include "engine/common.h"

TileMap::TileMap(uint8_t xc, uint8_t yc, uint8_t tw, uint8_t th, uint16_t* ts) {
    this->xCount = xc;
    this->yCount = yc;
    this->tileWidth = tw;
    this->tileHeight = th;
    this->tiles = ts;
    this->width = xc * tw;
    this->height = yc * th;
}

TileMap::~TileMap() {
    delete[] this->tiles;
}

void TileMap::addTileInfo(uint16_t index, const TileInfo &tinfo) {
    if(index >= this->tileInfoList.size())
        this->tileInfoList.resize(index + 1);
    this->tileInfoList[index] = tinfo;
}

TileCollisionType TileMap::getCollisionTile(uint16_t x, uint16_t y) {
    // This includes negative positions, which arrive here as large numbers
    if(x >= this->width || y >= this->height)
        return NOPASS;
    uint16_t tile = this->tiles[(y / this->tileHeight) * this->xCount + x / this->tileWidth];
    return this->tileInfoList[tile].collisionType;
}

void TileMap::draw(Display *display, uint16_t screenx, uint16_t screeny) {
    for (int y = 0; y < yCount; y++) {
        int16_t ty = y * this->tileHeight - screeny;
        if(ty + tileHeight <= 0 || ty >= DISPLAY_HEIGHT)
            continue;
        for (int x = 0; x < xCount; x++) {
            int16_t tx = x * this->tileWidth - screenx;
            if(tx + tileWidth <= 0 || tx >= DISPLAY_WIDTH)
                continue;
            const TileInfo &tinfo = this->tileInfoList[this->tiles[y*xCount+x]];
            if(tinfo.type == COLORFILL)
                display->fillRect(Rect2(tx, ty, this->tileWidth, this->tileHeight), tinfo.color);
            else if(tinfo.type == SPRITE)
                tinfo.sprite->drawSprite(display, tinfo.textureID, Vec2(tx, ty));
        }
    }
}

TileMap *createCheckerboard(uint8_t xCount, uint8_t yCount, uint8_t tileWidth, uint8_t tileHeight, Color first, Color second) {
    uint16_t *tiles = new uint16_t[xCount*yCount];
    bool colorFlip = true;
    for (int y = 0; y < yCount; y++) {
        for (int x = 0; x < xCount; x++) {
            colorFlip = !colorFlip;
            tiles[y*xCount+x] = colorFlip ? 1 : 2;
        }
        colorFlip = !colorFlip;
    }
    TileMap *map = new TileMap(xCount, yCount, tileWidth, tileHeight, tiles);

    TileInfo tinfo;
    tinfo.type = COLORFILL;
    tinfo.color = first;
    map->addTileInfo(1, tinfo);
    tinfo.color = second;
    map->addTileInfo(2, tinfo);
    return map;
}
