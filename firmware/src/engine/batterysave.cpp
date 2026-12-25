#include "engine/batterysave.h"

#include <stdio.h>
#include <string.h>

#include "drivers/checksum.h"
#include "engine/cardsave.h"
#include "engine/gamesave.h"
#include "engine/storage.h"

// Save once a game has not changed its memory for this long. Some games change it all
// the time, so do not wait forever.
#define SAVE_QUIET_MS 1000
#define SAVE_LIMIT_MS 60000

BatterySave::BatterySave(const char *path) {
    this->path = new char[strlen(path) + 1];
    strcpy(this->path, path);
}

BatterySave::~BatterySave() {
    delete[] this->path;
}

bool BatterySave::load(uint32_t gameId, uint8_t *data, uint32_t size, uint8_t *clock) {
    this->gameId = gameId;
    this->data = data;
    this->size = size;
    this->clock = clock;
    const bool ok = this->loadFile();
    if(!ok)
        this->close();
    return ok;
}

// The flash only has a save if it is newer than the one on the card. Either the card
// failed, or older firmware wrote it. Then it moves to the card.
bool BatterySave::loadFile() {
    CardSaveResult result = loadCardSave(this->path, this->data, this->size, this->clock);
    if(result == CARD_SAVE_ERROR)
        return false;
    uint32_t fileChecksum = fastCrc32(this->data, this->size);
    uint8_t unused[GAME_CLOCK_SIZE];
    if(!loadGameSave(this->gameId, this->data, this->size, this->clock != NULL ? this->clock : unused))
        return true;
    // The player may have copied a different one to the card
    bool different = result == CARD_SAVE_LOADED && fastCrc32(this->data, this->size) != fileChecksum;
    if((!different || keepOldCardSave(this->path)) && this->storeFile())
        printf("[BatterySave] Moved the save to the SD card\n");
    return true;
}

bool BatterySave::storeFile() {
    if(!storeCardSave(this->path, this->data, this->size, this->clock))
        return false;
    deleteGameSave(this->gameId);
    return true;
}

void BatterySave::store() {
    static const uint8_t noClock[GAME_CLOCK_SIZE] = {};
    // Try again with a card that was taken out and put back
    bool ok = this->storeFile() || (openStorage() == STORAGE_READY && this->storeFile());
    if(!ok)
        ok = storeGameSave(this->gameId, this->data, this->size, this->clock != NULL ? this->clock : noClock);
    this->isFailed = !ok;
    this->quietTime = this->unsavedTime = 0;
}

void BatterySave::update(bool isChanged, uint16_t deltaTimeMS) {
    if(this->data == NULL || (!isChanged && this->unsavedTime == 0))
        return;
    this->quietTime = isChanged ? 0 : this->quietTime + deltaTimeMS;
    this->unsavedTime += deltaTimeMS > 0 ? deltaTimeMS : 1;
    if(this->quietTime >= SAVE_QUIET_MS || this->unsavedTime >= SAVE_LIMIT_MS)
        this->store();
}

bool BatterySave::finish(bool isChanged) {
    if(this->data != NULL && (isChanged || this->unsavedTime > 0 || this->isFailed))
        this->store();
    return !this->isFailed;
}

void BatterySave::close() {
    this->data = this->clock = NULL;
}
