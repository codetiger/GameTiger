#include "engine/cardsave.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "drivers/checksum.h"
#include "engine/crc32.h"
#include "engine/gamesave.h"
#include "fatfs/ff.h"

// A save is first written to the journal, then to its own file. The header of the
// journal is written once its data is complete, and erased at the end. So one of
// the two files is always good. Renaming files instead is not safe, as FAT changes
// several places for that.
#define JOURNAL CARD_SAVE_FOLDER "/.journal"
#define JOURNAL_MAGIC 0x4a534247 // "GBSJ"
#define SECTOR 512
#define MAX_PATH 300

struct JournalHeader {
    uint32_t magic;
    uint32_t checksum; // Of the rest
    uint32_t size;
    uint32_t dataChecksum;
    char path[MAX_PATH];
    uint8_t unused[SECTOR - 16 - MAX_PATH];
};
static_assert(sizeof(JournalHeader) == SECTOR, "Written as one sector, so that it is complete or missing");

// What VBA, mGBA and others add for the clock. The time says when it was saved,
// which the console does not know.
struct ClockData {
    uint32_t clock[5], latched[5];
    uint64_t time;
};
#define CLOCK_DATA_SIZE 48
#define OLD_CLOCK_DATA_SIZE 44 // With a shorter time
#define UNKNOWN_TIME 1798070400 // Any date that is not far away
static_assert(sizeof(ClockData) == CLOCK_DATA_SIZE);

static uint32_t headerChecksum(const JournalHeader &header) {
    const int start = offsetof(JournalHeader, size);
    return crc32((const uint8_t*)&header + start, sizeof(header) - start);
}

static bool writeAll(FIL &file, const void *data, UINT size) {
    UINT written;
    return f_write(&file, data, size, &written) == FR_OK && written == size;
}

static bool readAll(FIL &file, void *data, UINT size) {
    UINT length;
    return f_read(&file, data, size, &length) == FR_OK && length == size;
}

static bool writeHeader(FIL &file, const JournalHeader &header) {
    return f_lseek(&file, 0) == FR_OK && writeAll(file, &header, sizeof(header)) && f_sync(&file) == FR_OK;
}

// Leaves the file open. The header is all zero if no save has to be finished.
static bool openJournal(FIL &file, JournalHeader &header) {
    if(f_open(&file, JOURNAL, FA_OPEN_ALWAYS | FA_READ | FA_WRITE) != FR_OK)
        return false;
    if(f_size(&file) >= SECTOR && !readAll(file, &header, SECTOR)) {
        f_close(&file);
        return false;
    }
    if(f_size(&file) < SECTOR || header.magic != JOURNAL_MAGIC || header.checksum != headerChecksum(header) || f_size(&file) < SECTOR + header.size)
        memset(&header, 0, sizeof(header));
    return true;
}

static bool eraseHeader(FIL &file, JournalHeader &header) {
    memset(&header, 0, sizeof(header));
    return writeHeader(file, header);
}

// Not inlined, so that its stack is free again before the rest
__attribute__((noinline)) static uint64_t readTime(const char *path, uint32_t size) {
    FIL file;
    ClockData data;
    uint64_t time = UNKNOWN_TIME;
    if(f_open(&file, path, FA_READ) != FR_OK)
        return time;
    if(f_size(&file) >= size + CLOCK_DATA_SIZE && f_lseek(&file, size) == FR_OK && readAll(file, &data, sizeof(data)))
        time = data.time;
    f_close(&file);
    return time;
}

CardSaveResult loadCardSave(const char *path, uint8_t *data, uint32_t size, uint8_t *clock) {
    FIL file;
    FRESULT result = f_open(&file, path, FA_READ);
    if(result == FR_NO_FILE || result == FR_NO_PATH)
        return CARD_SAVE_NONE;
    if(result != FR_OK)
        return CARD_SAVE_ERROR;
    // Files of other emulators can be shorter, for cartridges with little memory
    uint32_t fileSize = f_size(&file);
    bool ok = readAll(file, data, fileSize < size ? fileSize : size);
    if(ok && clock != NULL && fileSize >= size + OLD_CLOCK_DATA_SIZE) {
        ClockData clockData;
        ok = readAll(file, &clockData, OLD_CLOCK_DATA_SIZE);
        for (int i = 0; ok && i < GAME_CLOCK_SIZE; i++)
            clock[i] = clockData.clock[i];
    }
    f_close(&file);
    return !ok ? CARD_SAVE_ERROR : fileSize == 0 ? CARD_SAVE_NONE : CARD_SAVE_LOADED;
}

bool storeCardSave(const char *path, const uint8_t *data, uint32_t size, const uint8_t *clock) {
    if(strlen(path) >= MAX_PATH)
        return false;
    ClockData clockData = {};
    uint32_t clockSize = 0;
    if(clock != NULL) {
        clockSize = CLOCK_DATA_SIZE;
        for (int i = 0; i < GAME_CLOCK_SIZE; i++)
            clockData.clock[i] = clockData.latched[i] = clock[i];
        clockData.time = readTime(path, size);
    }
    FRESULT result = f_mkdir(CARD_SAVE_FOLDER);
    if(result != FR_OK && result != FR_EXIST)
        return false;

    FIL file; // Only one at a time, as the stack is small
    JournalHeader header;
    if(!openJournal(file, header))
        return false;
    bool ok = true;
    if(header.magic != 0) // An earlier try. Do not touch the save of another game.
        ok = strcmp(header.path, path) == 0 && eraseHeader(file, header);
    if(!ok) {
        f_close(&file);
        return false;
    }
    memset(&header, 0, sizeof(header));
    header.magic = JOURNAL_MAGIC;
    header.size = size + clockSize;
    header.dataChecksum = fastCrc32((const uint8_t*)&clockData, clockSize, fastCrc32(data, size));
    strcpy(header.path, path);
    header.checksum = headerChecksum(header);
    ok = f_lseek(&file, SECTOR) == FR_OK && writeAll(file, data, size) && writeAll(file, &clockData, clockSize) && f_sync(&file) == FR_OK;
    ok = ok && writeHeader(file, header);
    ok = f_close(&file) == FR_OK && ok;
    if(!ok)
        return false;

    if(f_open(&file, path, FA_OPEN_ALWAYS | FA_WRITE) != FR_OK)
        return false;
    ok = writeAll(file, data, size) && writeAll(file, &clockData, clockSize);
    ok = f_close(&file) == FR_OK && ok;
    if(!ok || !openJournal(file, header))
        return false;
    ok = eraseHeader(file, header);
    return f_close(&file) == FR_OK && ok;
}

// Copies the data of the journal, or only checks it if path is NULL
static bool copyJournal(FIL *files, uint8_t *buffer, const JournalHeader &header, const char *path) {
    if(f_lseek(&files[0], SECTOR) != FR_OK || (path != NULL && f_open(&files[1], path, FA_OPEN_ALWAYS | FA_WRITE) != FR_OK))
        return false;
    uint32_t checksum = 0;
    bool ok = true;
    for (uint32_t done = 0; ok && done < header.size;) {
        uint32_t size = header.size - done < SECTOR ? header.size - done : SECTOR;
        ok = readAll(files[0], buffer, size) && (path == NULL || writeAll(files[1], buffer, size));
        checksum = fastCrc32(buffer, size, checksum);
        done += size;
    }
    if(path != NULL)
        ok = f_close(&files[1]) == FR_OK && ok;
    return ok && checksum == header.dataChecksum;
}

bool finishCardSave() {
    FILINFO info;
    FRESULT result = f_stat(JOURNAL, &info);
    if(result == FR_NO_FILE || result == FR_NO_PATH)
        return true;
    // Too much for the stack
    struct Work {
        FIL files[2];
        JournalHeader header;
        uint8_t buffer[SECTOR];
    };
    Work *work = new Work;
    bool ok = result == FR_OK && openJournal(work->files[0], work->header);
    if(ok) {
        if(work->header.magic != 0) {
            printf("[CardSave] Finishing %s\n", work->header.path);
            // Data that is not correct was never complete, so the file has the last good save
            if(copyJournal(work->files, work->buffer, work->header, NULL))
                ok = copyJournal(work->files, work->buffer, work->header, work->header.path);
            else
                ok = !f_error(&work->files[0]);
            ok = ok && eraseHeader(work->files[0], work->header);
        }
        ok = f_close(&work->files[0]) == FR_OK && ok;
    }
    delete work;
    return ok;
}

bool keepOldCardSave(const char *path) {
    char oldPath[MAX_PATH + 4];
    snprintf(oldPath, sizeof(oldPath), "%s.old", path);
    FRESULT result = f_unlink(oldPath);
    return (result == FR_OK || result == FR_NO_FILE) && f_rename(path, oldPath) == FR_OK;
}
