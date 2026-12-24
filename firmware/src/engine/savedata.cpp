#include "engine/savedata.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "drivers/saveflash.h"

// Every save writes a complete record to the next free page, so the previous
// record stays valid until the new one is complete. A sector is only erased when
// the newest record is in another one. After a power cut the newest record with
// a correct checksum counts.

#define MAX_SCORES 32
#define RECORD_MAGIC 0x31535447 // "GTS1", change it if old records can't be read any more

// Only add new fields at the end. Records with fewer fields can still be read,
// and the missing fields keep their defaults.
struct __attribute__((packed)) SaveData {
    uint32_t scores[MAX_SCORES] = {};
    Settings settings;
};

struct RecordHeader {
    uint32_t magic;
    uint32_t checksum; // Of everything that follows, up to the end of the data
    uint32_t sequence;
    uint32_t size;
};

struct __attribute__((packed)) Record {
    RecordHeader header;
    SaveData data;
};
#define CHECKSUM_START offsetof(RecordHeader, sequence)
#define DATA_START offsetof(Record, data)
static_assert(sizeof(Record) <= SAVE_PAGE_SIZE, "A record must fit into a page");

static SaveData saveData;
static uint32_t sequence;
static int newestPage;

static uint32_t crc32(const uint8_t *data, uint32_t size) {
    uint32_t crc = 0xffffffff;
    for (uint32_t i = 0; i < size; i++) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; bit++)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320 : 0);
    }
    return ~crc;
}

static RecordHeader readHeader(const uint8_t *page) {
    RecordHeader header;
    memcpy(&header, page, sizeof(header));
    return header;
}

static bool isValid(const uint8_t *page) {
    RecordHeader header = readHeader(page);
    return header.magic == RECORD_MAGIC && header.size <= SAVE_PAGE_SIZE - DATA_START
        && header.checksum == crc32(page + CHECKSUM_START, DATA_START - CHECKSUM_START + header.size);
}

static bool isBlank(const uint8_t *page) {
    for (int i = 0; i < SAVE_PAGE_SIZE; i++)
        if(page[i] != 0xff)
            return false;
    return true;
}

static bool writeSaveData() {
    uint8_t buffer[SAVE_PAGE_SIZE];
    memset(buffer, 0xff, sizeof(buffer));
    Record record = {{RECORD_MAGIC, 0, sequence + 1, sizeof(SaveData)}, saveData};
    record.header.checksum = crc32((const uint8_t*)&record + CHECKSUM_START, sizeof(record) - CHECKSUM_START);
    memcpy(buffer, &record, sizeof(record));

    int page = (newestPage + 1) % SAVE_PAGES;
    for (int tries = 0; tries < SAVE_PAGES; tries++) {
        int sector = page / SAVE_PAGES_PER_SECTOR;
        if(page % SAVE_PAGES_PER_SECTOR == 0) {
            // Never erase the last good record
            if(newestPage >= 0 && sector == newestPage / SAVE_PAGES_PER_SECTOR)
                break;
            eraseSaveSector(sector);
        }
        // A power cut or a worn page can leave a page that is not blank
        if(isBlank(readSavePage(page))) {
            writeSavePage(page, buffer);
            if(memcmp(readSavePage(page), buffer, SAVE_PAGE_SIZE) == 0) {
                newestPage = page;
                sequence++;
                return true;
            }
        }
        page = (page + 1) % SAVE_PAGES;
    }
    printf("[SaveData] Saving failed\n");
    return false;
}

void loadSaveData() {
    saveData = SaveData();
    sequence = 0;
    newestPage = -1;
    for (int page = 0; page < SAVE_PAGES; page++) {
        const uint8_t *data = readSavePage(page);
        if(!isValid(data))
            continue;
        uint32_t pageSequence = readHeader(data).sequence;
        if(newestPage < 0 || pageSequence > sequence) {
            sequence = pageSequence;
            newestPage = page;
        }
    }

    if(newestPage >= 0) {
        const uint8_t *data = readSavePage(newestPage);
        uint32_t size = readHeader(data).size;
        memcpy(&saveData, data + DATA_START, size < sizeof(SaveData) ? size : sizeof(SaveData));
    } else {
        // Older firmware marked its high scores with 64 and 128 in the first two entries
        const uint32_t *oldScores = readOldHighScores();
        if(oldScores && oldScores[0] == 64 && oldScores[1] == 128) {
            memcpy(&saveData.scores[2], &oldScores[2], sizeof(saveData.scores) - 2 * sizeof(uint32_t));
            writeSaveData();
            printf("[SaveData] Took over old high scores\n");
        }
    }
    printf("[SaveData] Record %lu in page %d\n", (unsigned long)sequence, newestPage);
}

const Settings &getSettings() {
    return saveData.settings;
}

void saveSettings(const Settings &settings) {
    if(memcmp(&saveData.settings, &settings, sizeof(settings)) == 0)
        return;
    saveData.settings = settings;
    writeSaveData();
}

uint32_t getHighScore(uint8_t screenId) {
    return screenId < MAX_SCORES ? saveData.scores[screenId] : 0;
}

void saveHighScore(uint8_t screenId, uint32_t highscore) {
    if(screenId >= MAX_SCORES || saveData.scores[screenId] == highscore)
        return;
    saveData.scores[screenId] = highscore;
    writeSaveData();
}

void resetHighScores() {
    memset(saveData.scores, 0, sizeof(saveData.scores));
    writeSaveData();
}
