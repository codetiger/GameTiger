#include "nes/nes.h"
#include "screens/cardgame.h"
#include "screens/nesscreen.h"

static RomCopy::Status checkNesRom(FIL &file, uint32_t &size) {
    uint8_t header[NES_HEADER_SIZE];
    UINT length;
    if(f_read(&file, header, sizeof(header), &length) != FR_OK)
        return RomCopy::READ_ERROR;
    NesInfo info;
    if(length < sizeof(header) || !nesReadHeader(header, info))
        return RomCopy::NOT_A_GAME;
    size = info.getFileSize();
    return nesIsSupported(info) ? RomCopy::COPYING : RomCopy::NOT_SUPPORTED;
}

static CardGame *createNes(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, uint32_t size, const char *savePath) {
    return new NesScreen(rcb, hscb, option, rom, savePath);
}

static const char *const nesFolders[] = {"/roms", "/", NULL};
static const char *const nesExtensions[] = {".nes", NULL};
static const RomFormat nesFormat = {nesFolders, nesExtensions, ".nes.sav", checkNesRom, NULL};

const CardGameKind nesGames = {NESSCREEN, "NES", false, &nesFormat, "No NES games in the folder roms", "This is not a NES game", "This kind of cartridge does not work yet", createNes};
