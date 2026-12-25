#include <stddef.h>
#include <string.h>

#include "engine/applink.h"
#include "screens/appscreen.h"
#include "screens/cardgame.h"

// Doom is a program of its own. Others that follow engine/applink.h work as well.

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
    return new AppScreen(rcb, hscb, option, rom, size);
}

static const char *const appFolders[] = {"/apps", "/", NULL};
static const char *const appExtensions[] = {".tiger", NULL};
static const RomFormat appFormat = {appFolders, appExtensions, ".tiger.sav", checkApp, NULL};

const CardGameKind doomGames = {DOOMSCREEN, "Doom", false, &appFormat, "Copy doom.tiger to the folder apps", "This is not a program for GameTiger", "This program needs another firmware", createApp};
