#include <stddef.h>
#include <string.h>

#include "engine/applink.h"
#include "screens/appscreen.h"
#include "screens/cardgame.h"

// Programs of their own, which follow engine/applink.h. The console finds their files on
// the card, so that nobody has to choose them. The emulator of a PC opens an image of a
// disk, and only those are in a list.

static_assert(sizeof(AppHeader) == APP_HEADER_SIZE);

static RomCopy::Status checkApp(FIL &file, uint32_t &size) {
    AppHeader header;
    UINT length;
    if(f_read(&file, &header, offsetof(AppHeader, keys), &length) != FR_OK)
        return RomCopy::READ_ERROR;
    if(length < offsetof(AppHeader, keys) || header.magic != APP_MAGIC || header.size < 2 * APP_HEADER_SIZE)
        return RomCopy::NOT_A_GAME;
    size = header.size;
    return header.version == APP_VERSION && header.address == APP_ADDRESS ? RomCopy::COPYING : RomCopy::NOT_SUPPORTED;
}

static CardGame *createApp(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, uint32_t size, const char *savePath) {
    return new AppScreen(DOOMSCREEN, "Doom", rcb, hscb, option, rom, size);
}

static const char *const appFolders[] = {"/apps", "/", NULL};
static const char *const appExtensions[] = {".tiger", NULL};
static const RomFormat doomFormat = {appFolders, appExtensions, ".tiger.sav", checkApp, NULL, "doom.tiger"};
static const RomFormat x86Format = {appFolders, appExtensions, ".tiger.sav", checkApp, NULL, "x86.tiger"};

const CardGameKind doomGames = {DOOMSCREEN, "Doom", false, &doomFormat, "Copy doom.tiger to the folder apps", "This is not a program for GameTiger", "This program needs another firmware", createApp};

// The first sector of a disk that a PC can start from ends with a mark. A CD has a name in its sector 16.
static RomCopy::Status checkDisk(FIL &file, uint32_t &size) {
    uint8_t mark[2];
    char name[5];
    UINT length;
    if(f_size(&file) < 512 || f_size(&file) % 512 != 0)
        return RomCopy::NOT_A_GAME;
    size = 512;
    if(f_lseek(&file, 0x8001) == FR_OK && f_read(&file, name, sizeof(name), &length) == FR_OK && length == sizeof(name) && memcmp(name, "CD001", sizeof(name)) == 0)
        return RomCopy::COPYING;
    if(f_lseek(&file, 510) != FR_OK || f_read(&file, mark, sizeof(mark), &length) != FR_OK || length != sizeof(mark))
        return RomCopy::READ_ERROR;
    return mark[0] == 0x55 && mark[1] == 0xaa ? RomCopy::COPYING : RomCopy::NOT_SUPPORTED;
}

static CardGame *createX86(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *program, uint32_t size, uint32_t fileId) {
    return new AppScreen(X86SCREEN, "PC Emulator", rcb, hscb, option, program, size, fileId);
}

static const char *const diskFolders[] = {"/x86/disks", NULL};
static const char *const diskExtensions[] = {".img", ".iso", NULL};
static const RomFormat diskFormat = {diskFolders, diskExtensions, "", checkDisk, NULL};

const CardGameKind x86Disks = {X86SCREEN, "PC Emulator", false, &diskFormat, "Copy .img or .iso files to x86/disks", "This is not an image of a disk", "A PC cannot start from this disk", NULL, NULL,
    &x86Format, "Copy x86.tiger to the folder apps", createX86};
