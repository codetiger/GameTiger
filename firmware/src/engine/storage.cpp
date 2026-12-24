#include "engine/storage.h"

#include <stdio.h>

#include "drivers/sdcard.h"
#include "fatfs/ff.h"
#include "fatfs/diskio.h"

static FATFS fileSystem;
static bool hasCard = false;

StorageStatus openStorage() {
    hasCard = false;
    FRESULT result = f_mount(&fileSystem, "", 1);
    printf("[Storage] Opened the card: %d\n", result);
    if(!hasCard)
        return STORAGE_NO_CARD;
    return result == FR_OK ? STORAGE_READY : result == FR_NO_FILESYSTEM ? STORAGE_UNKNOWN_FORMAT : STORAGE_ERROR;
}

uint32_t getStorageSize() {
    return sdGetSectorCount() / (100 * 1000 * 1000 / SD_SECTOR_SIZE);
}

// FatFs calls these

DSTATUS disk_initialize(BYTE drive) {
    hasCard = sdInit();
    return hasCard ? 0 : STA_NOINIT;
}

DSTATUS disk_status(BYTE drive) {
    return hasCard ? 0 : STA_NOINIT;
}

DRESULT disk_read(BYTE drive, BYTE *data, LBA_t sector, UINT count) {
    return sdRead(sector, data, count) ? RES_OK : RES_ERROR;
}

DRESULT disk_write(BYTE drive, const BYTE *data, LBA_t sector, UINT count) {
    return sdWrite(sector, data, count) ? RES_OK : RES_ERROR;
}

DRESULT disk_ioctl(BYTE drive, BYTE command, void *data) {
    switch(command) {
        case CTRL_SYNC: // Writes only return once they are done
            return RES_OK;
        case GET_SECTOR_COUNT:
            *(LBA_t*)data = sdGetSectorCount();
            return RES_OK;
        case GET_BLOCK_SIZE:
            *(DWORD*)data = 1; // Not known
            return RES_OK;
        default:
            return RES_PARERR;
    }
}
