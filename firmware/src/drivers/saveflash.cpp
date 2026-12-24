#include "drivers/saveflash.h"

#include <stdio.h>

#include "hardware/flash.h"
#include "pico/flash.h"
#include "pico/platform.h"

#define SAVE_AREA_OFFSET (PICO_FLASH_SIZE_BYTES - SAVE_AREA_SIZE)
#define GAME_SAVE_AREA_OFFSET (SAVE_AREA_OFFSET - GAME_SAVE_AREA_SIZE)
#define ROM_AREA_OFFSET (GAME_SAVE_AREA_OFFSET - ROM_AREA_SIZE)
#define OLD_HIGHSCORE_OFFSET (1536 * 1024)

static_assert(SAVE_PAGE_SIZE == FLASH_PAGE_SIZE, "Unexpected page size");
static_assert(SAVE_PAGE_SIZE * SAVE_PAGES_PER_SECTOR == FLASH_SECTOR_SIZE, "Unexpected sector size");
static_assert(ROM_AREA_OFFSET == LINKER_FLASH_SIZE, "The flash size in CMakeLists.txt does not match the board");
static_assert(SAVE_AREA_OFFSET % FLASH_SECTOR_SIZE == 0 && GAME_SAVE_AREA_OFFSET % FLASH_SECTOR_SIZE == 0, "The save areas must start at a sector");

static_assert(ROM_AREA_OFFSET % FLASH_BLOCK_SIZE == 0 && ROM_AREA_SIZE % FLASH_BLOCK_SIZE == 0 && ROM_BLOCK_SIZE == FLASH_BLOCK_SIZE, "Whole blocks are erased");

extern char __flash_binary_end;

struct FlashJob {
    uint32_t offset;
    uint32_t size;
    const uint8_t *data; // NULL to erase
};

static void runJob(void *param) {
    const FlashJob *job = (const FlashJob*)param;
    if(job->data)
        flash_range_program(job->offset, job->data, job->size);
    else
        flash_range_erase(job->offset, job->size);
}

static void run(FlashJob job) {
    int result = flash_safe_execute(runJob, &job, 1000);
    if(result != PICO_OK)
        printf("[SaveFlash] Flash access failed: %d\n", result);
}

const uint8_t *readSavePage(int page) {
    // Read past the cache, to see what is really in the flash
    return (const uint8_t*)(XIP_NOCACHE_NOALLOC_BASE + SAVE_AREA_OFFSET + page * SAVE_PAGE_SIZE);
}

void writeSavePage(int page, const uint8_t *data) {
    run({SAVE_AREA_OFFSET + (uint32_t)page * SAVE_PAGE_SIZE, SAVE_PAGE_SIZE, data});
}

void eraseSaveSector(int sector) {
    run({SAVE_AREA_OFFSET + (uint32_t)sector * FLASH_SECTOR_SIZE, FLASH_SECTOR_SIZE, NULL});
}

const uint8_t *readGameSector(int sector) {
    return (const uint8_t*)(XIP_NOCACHE_NOALLOC_BASE + GAME_SAVE_AREA_OFFSET + sector * SAVE_SECTOR_SIZE);
}

void writeGamePage(int sector, int page, const uint8_t *data) {
    run({GAME_SAVE_AREA_OFFSET + (uint32_t)sector * SAVE_SECTOR_SIZE + page * SAVE_PAGE_SIZE, SAVE_PAGE_SIZE, data});
}

void eraseGameSector(int sector) {
    run({GAME_SAVE_AREA_OFFSET + (uint32_t)sector * SAVE_SECTOR_SIZE, SAVE_SECTOR_SIZE, NULL});
}

const uint8_t *getRomAddress() {
    return (const uint8_t*)(XIP_BASE + ROM_AREA_OFFSET);
}

const uint8_t *readRomFlash(int sector) {
    return (const uint8_t*)(XIP_NOCACHE_NOALLOC_BASE + ROM_AREA_OFFSET + sector * SAVE_SECTOR_SIZE);
}

void eraseRomBlock(int block) {
    run({ROM_AREA_OFFSET + (uint32_t)block * ROM_BLOCK_SIZE, ROM_BLOCK_SIZE, NULL});
}

void writeRomSector(int sector, const uint8_t *data) {
    run({ROM_AREA_OFFSET + (uint32_t)sector * SAVE_SECTOR_SIZE, SAVE_SECTOR_SIZE, data});
}

const uint32_t *readOldHighScores() {
    uint32_t address = XIP_BASE + OLD_HIGHSCORE_OFFSET;
    return (uint32_t)&__flash_binary_end <= address ? (const uint32_t*)address : NULL;
}
