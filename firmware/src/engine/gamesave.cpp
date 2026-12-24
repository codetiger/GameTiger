#include "engine/gamesave.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "drivers/checksum.h"
#include "drivers/saveflash.h"
#include "engine/crc32.h"

// Each copy has one sector for its header, followed by the data. The header is
// erased first and written last, so a copy with a header is complete.
#define COPIES 2
#define COPY_SECTORS (1 + GAME_SAVE_MAX_SIZE / SAVE_SECTOR_SIZE)
#define SLOTS (GAME_SAVE_SECTORS / (COPIES * COPY_SECTORS))
#define HEADER_MAGIC 0x56534247 // "GBSV"

struct GameSaveHeader {
    uint32_t magic;
    uint32_t checksum; // Of the rest of the header
    uint32_t sequence;
    uint32_t gameId;
    uint32_t size;
    uint32_t dataChecksum;
    uint8_t clock[8];
};
#define CHECKSUM_START offsetof(GameSaveHeader, sequence)
static_assert(sizeof(GameSaveHeader) <= SAVE_PAGE_SIZE, "The header must fit into a page");
static_assert(sizeof(GameSaveHeader::clock) >= GAME_CLOCK_SIZE, "The clock must fit into the header");

static int firstSector(int slot, int copy) {
    return (slot * COPIES + copy) * COPY_SECTORS;
}

static uint32_t headerChecksum(const GameSaveHeader &header) {
    return crc32((const uint8_t*)&header + CHECKSUM_START, sizeof(header) - CHECKSUM_START);
}

static bool readHeader(int slot, int copy, GameSaveHeader &header) {
    memcpy(&header, readGameSector(firstSector(slot, copy)), sizeof(header));
    return header.magic == HEADER_MAGIC && header.size <= GAME_SAVE_MAX_SIZE && header.checksum == headerChecksum(header);
}

// The slot of the game, or else an unused one, or -1
static int findSlot(uint32_t gameId) {
    int unused = -1;
    for (int slot = 0; slot < SLOTS; slot++) {
        bool used = false;
        for (int copy = 0; copy < COPIES; copy++) {
            GameSaveHeader header;
            if(!readHeader(slot, copy, header))
                continue;
            if(header.gameId == gameId)
                return slot;
            used = true;
        }
        if(!used && unused < 0)
            unused = slot;
    }
    return unused;
}

// The newest good copy in the slot, or -1
static int findNewest(int slot, uint32_t gameId, GameSaveHeader &newest) {
    int result = -1;
    for (int copy = 0; copy < COPIES; copy++) {
        GameSaveHeader header;
        if(!readHeader(slot, copy, header) || header.gameId != gameId || (result >= 0 && header.sequence < newest.sequence))
            continue;
        if(fastCrc32(readGameSector(firstSector(slot, copy) + 1), header.size) != header.dataChecksum)
            continue;
        newest = header;
        result = copy;
    }
    return result;
}

void deleteGameSave(uint32_t gameId) {
    int slot = findSlot(gameId);
    GameSaveHeader newest;
    int last = slot >= 0 ? findNewest(slot, gameId, newest) : -1;
    // The newest one last, so that an old one cannot come back
    for (int i = 1; i <= COPIES && slot >= 0; i++) {
        int copy = (last + i + COPIES) % COPIES;
        GameSaveHeader header;
        if(readHeader(slot, copy, header) && header.gameId == gameId)
            eraseGameSector(firstSector(slot, copy));
    }
}

bool loadGameSave(uint32_t gameId, uint8_t *data, uint32_t size, uint8_t *clock) {
    int slot = findSlot(gameId);
    GameSaveHeader header;
    int copy = slot >= 0 ? findNewest(slot, gameId, header) : -1;
    if(copy < 0 || header.size != size)
        return false;
    memcpy(data, readGameSector(firstSector(slot, copy) + 1), size);
    memcpy(clock, header.clock, GAME_CLOCK_SIZE);
    return true;
}

bool storeGameSave(uint32_t gameId, const uint8_t *data, uint32_t size, const uint8_t *clock) {
    int slot = findSlot(gameId);
    if(slot < 0 || size > GAME_SAVE_MAX_SIZE || size % SAVE_SECTOR_SIZE != 0) {
        printf("[GameSave] No space for this game\n");
        return false;
    }

    GameSaveHeader newest, old;
    int newestCopy = findNewest(slot, gameId, newest);
    if(newestCopy >= 0 && newest.size == size && memcmp(newest.clock, clock, GAME_CLOCK_SIZE) == 0
        && memcmp(readGameSector(firstSector(slot, newestCopy) + 1), data, size) == 0)
        return true;

    int copy = newestCopy == 0 ? 1 : 0;
    int sector = firstSector(slot, copy);
    // Keep parts that are the same. After a power cut they can look right, but
    // fade later, so then write everything.
    bool complete = readHeader(slot, copy, old);
    eraseGameSector(sector);
    for (uint32_t start = 0; start < size; start += SAVE_SECTOR_SIZE) {
        int dataSector = sector + 1 + start / SAVE_SECTOR_SIZE;
        if(complete && memcmp(readGameSector(dataSector), data + start, SAVE_SECTOR_SIZE) == 0)
            continue;
        eraseGameSector(dataSector);
        for (int page = 0; page < SAVE_PAGES_PER_SECTOR; page++)
            writeGamePage(dataSector, page, data + start + page * SAVE_PAGE_SIZE);
    }

    GameSaveHeader header = {HEADER_MAGIC, 0, newestCopy >= 0 ? newest.sequence + 1 : 1, gameId, size, fastCrc32(data, size), {}};
    memcpy(header.clock, clock, GAME_CLOCK_SIZE);
    header.checksum = headerChecksum(header);
    uint8_t page[SAVE_PAGE_SIZE];
    memset(page, 0xff, sizeof(page));
    memcpy(page, &header, sizeof(header));
    bool ok = memcmp(readGameSector(sector + 1), data, size) == 0;
    if(ok) {
        writeGamePage(sector, 0, page);
        ok = memcmp(readGameSector(sector), page, sizeof(page)) == 0;
    }
    printf("[GameSave] %s slot %d copy %d\n", ok ? "Saved to" : "Could not write to", slot, copy);
    return ok;
}
