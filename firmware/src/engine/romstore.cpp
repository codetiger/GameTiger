#include "engine/romstore.h"

#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "drivers/saveflash.h"
#include "engine/cardsave.h"
#include "engine/crc32.h"
#include "engine/font.h"

// The last sector of the area says which game is in it. It is erased first and
// written last, so a game that was only partly copied is never used.
struct RomHeader {
    uint32_t magic;
    uint32_t fileId;
    uint32_t size;
    uint32_t checksum; // Of the fields before it
};
#define HEADER_MAGIC 0x4d4f5247 // "GROM"
#define HEADER_BLOCK (ROM_AREA_SIZE / ROM_BLOCK_SIZE - 1)
#define HEADER_SECTOR (ROM_AREA_SIZE / SAVE_SECTOR_SIZE - 1)
#define MAX_ROM_SIZE (HEADER_BLOCK * ROM_BLOCK_SIZE)
#define SECTORS_PER_STEP 4

static uint32_t headerChecksum(const RomHeader &header) {
    return crc32((const uint8_t*)&header, offsetof(RomHeader, checksum));
}

static bool isGame(const RomFormat &format, const FILINFO &info) {
    // macOS adds a hidden file that starts with a dot for each file
    if(info.fattrib & (AM_DIR | AM_HID) || info.fname[0] == '.')
        return false;
    const char *dot = strrchr(info.fname, '.');
    for (const char *const *extension = format.extensions; dot != NULL && *extension != NULL; extension++)
        if(strcasecmp(dot, *extension) == 0)
            return true;
    return false;
}

// Leaves out what the fonts do not have, and turns brackets into spaces
static void copyText(char *dest, size_t size, std::string_view text) {
    size_t length = 0;
    while(!text.empty()) {
        const char *start = text.data();
        uint32_t character = nextCharacter(text);
        size_t bytes = text.data() - start;
        if(character >= 0x300 && character < 0x370) // Accents that follow their letter
            continue;
        if(!hasGlyph(character) || character == 0xa0 || (character < 0x80 && strchr("()[]_", character))) {
            start = " ";
            bytes = 1;
        }
        if(length + bytes >= size)
            break;
        if(*start == ' ' && (length == 0 || dest[length - 1] == ' '))
            continue;
        memcpy(dest + length, start, bytes);
        length += bytes;
    }
    while(length > 0 && dest[length - 1] == ' ')
        length--;
    dest[length] = 0;
}

static void setNames(RomEntry &entry, const char *name) {
    const char *end = strrchr(name, '.');
    const char *split = name + strcspn(name, "([");
    if(split > end)
        split = end;
    copyText(entry.title, sizeof(entry.title), std::string_view(name, split - name));
    copyText(entry.details, sizeof(entry.details), std::string_view(split, end - split));
    if(entry.title[0] == 0) // For example only Japanese letters
        snprintf(entry.title, sizeof(entry.title), "Game %d", entry.fileNumber);
}

int listRoms(const RomFormat &format, RomEntry *entries, int maxCount) {
    int count = 0;
    for (uint8_t i = 0; format.folders[i] != NULL; i++) {
        DIR folder;
        FILINFO info;
        if(f_opendir(&folder, format.folders[i]) != FR_OK)
            continue;
        for (uint16_t number = 0; f_readdir(&folder, &info) == FR_OK && info.fname[0] != 0; number++) {
            if(!isGame(format, info))
                continue;
            if(entries != NULL && count < maxCount) {
                RomEntry &entry = entries[count];
                entry.fileNumber = number;
                entry.folder = i;
                setNames(entry, info.fname);
            }
            count++;
        }
        f_closedir(&folder);
    }
    return count;
}

// Opens the file and finds out if it is a game that fits
RomCopy::Status RomCopy::check(const RomEntry &entry) {
    DIR folder;
    FILINFO info;
    if(f_opendir(&folder, this->format.folders[entry.folder]) != FR_OK)
        return READ_ERROR;
    for (int i = 0; i <= entry.fileNumber; i++)
        if(f_readdir(&folder, &info) != FR_OK || info.fname[0] == 0)
            return READ_ERROR;
    f_closedir(&folder);

    char path[sizeof(info.fname) + 12];
    snprintf(path, sizeof(path), "%s/%s", this->format.folders[entry.folder], info.fname);
    if(!isGame(this->format, info) || f_open(&this->file, path, FA_READ) != FR_OK)
        return READ_ERROR;
    this->isOpen = true;
    snprintf(this->savePath, sizeof(this->savePath), "%s/%.*s%s", CARD_SAVE_FOLDER, (int)(strrchr(info.fname, '.') - info.fname), info.fname, this->format.saveExtension);

    // The file system does not notice when a file is replaced, but its date changes
    uint32_t id[] = {crc32((const uint8_t*)path, strlen(path)), (uint32_t)info.fsize, info.fdate, info.ftime};
    this->fileId = crc32((const uint8_t*)id, sizeof(id));

    Status status = this->format.check(this->file, this->size);
    if(status != COPYING)
        return status;
    if(f_lseek(&this->file, 0) != FR_OK)
        return READ_ERROR;
    if(this->size > MAX_ROM_SIZE)
        return TOO_LARGE;
    return info.fsize < this->size ? INCOMPLETE : COPYING;
}

RomCopy::Status RomCopy::open(const RomEntry &entry) {
    this->close();
    this->size = this->done = 0;
    Status status = this->check(entry);
    if(status != COPYING) {
        this->close();
        return status;
    }
    RomHeader header;
    memcpy(&header, readRomFlash(HEADER_SECTOR), sizeof(header));
    if(header.magic == HEADER_MAGIC && header.checksum == headerChecksum(header) && header.fileId == this->fileId && header.size == this->size) {
        this->close();
        return READY;
    }
    eraseRomBlock(HEADER_BLOCK);
    return COPYING;
}

RomCopy::Status RomCopy::copyPart() {
    static_assert(SAVE_SECTOR_SIZE * SECTORS_PER_STEP <= ROM_BLOCK_SIZE);
    uint8_t *buffer = new uint8_t[SAVE_SECTOR_SIZE];
    Status status = COPYING;
    for (int i = 0; i < SECTORS_PER_STEP && status == COPYING; i++) {
        int sector = this->done / SAVE_SECTOR_SIZE;
        UINT length;
        const uint32_t left = this->size - this->done, part = left < SAVE_SECTOR_SIZE ? left : SAVE_SECTOR_SIZE;
        if(f_read(&this->file, buffer, part, &length) != FR_OK || length != part)
            status = READ_ERROR;
        else {
            memset(buffer + part, 0xff, SAVE_SECTOR_SIZE - part);
            writeRomSector(sector, buffer);
            if(memcmp(readRomFlash(sector), buffer, SAVE_SECTOR_SIZE) != 0)
                status = FLASH_ERROR;
            else
                this->done += part;
        }
        if(this->done == this->size)
            break;
    }
    if(status == COPYING && this->done == this->size) {
        memset(buffer, 0xff, SAVE_SECTOR_SIZE);
        RomHeader header = {HEADER_MAGIC, this->fileId, this->size, 0};
        header.checksum = headerChecksum(header);
        memcpy(buffer, &header, sizeof(header));
        writeRomSector(HEADER_SECTOR, buffer);
        status = memcmp(readRomFlash(HEADER_SECTOR), buffer, SAVE_SECTOR_SIZE) == 0 ? READY : FLASH_ERROR;
    }
    delete[] buffer;
    return status;
}

RomCopy::Status RomCopy::step() {
    if(!this->isOpen)
        return READ_ERROR;
    if(this->done % ROM_BLOCK_SIZE == 0)
        eraseRomBlock(this->done / ROM_BLOCK_SIZE);
    Status status = this->copyPart();
    if(status != COPYING) {
        printf("[RomStore] Copied %lu bytes: %d\n", (unsigned long)this->done, status);
        this->close();
    }
    return status;
}

void RomCopy::close() {
    if(this->isOpen)
        f_close(&this->file);
    this->isOpen = false;
}

const uint8_t *RomCopy::getRom() {
    return getRomAddress();
}

uint32_t RomCopy::getRomSize() {
    RomHeader header;
    memcpy(&header, readRomFlash(HEADER_SECTOR), sizeof(header));
    return header.size;
}
