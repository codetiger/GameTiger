#include "screens/cardgame.h"
#include "screens/gameboyscreen.h"

// The header of a cartridge
#define ROM_HEADER_SIZE 0x150
#define ROM_TITLE 0x134
#define ROM_SIZE_CODE 0x148
#define ROM_CHECKSUM 0x14d

static RomCopy::Status checkGameBoyRom(FIL &file, uint32_t &size) {
    uint8_t header[ROM_HEADER_SIZE];
    UINT length;
    if(f_read(&file, header, sizeof(header), &length) != FR_OK)
        return RomCopy::READ_ERROR;
    if(length < sizeof(header))
        return RomCopy::NOT_A_GAME;
    uint8_t checksum = 0;
    for (int i = ROM_TITLE; i < ROM_CHECKSUM; i++)
        checksum -= header[i] + 1;
    if(checksum != header[ROM_CHECKSUM] || header[ROM_SIZE_CODE] > 8)
        return RomCopy::NOT_A_GAME;
    size = 0x8000u << header[ROM_SIZE_CODE];
    return RomCopy::COPYING;
}

static CardGame *createGameBoy(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, uint32_t size, const char *savePath) {
    return new GameBoyScreen(rcb, hscb, option, rom, savePath);
}

static const char *const folders[] = {"/roms", "/", NULL};
static const char *const extensions[] = {".gb", ".gbc", NULL};
static const RomFormat gameBoyFormat = {folders, extensions, ".sav", checkGameBoyRom, NULL};

const CardGameKind gameBoyGames = {GAMEBOYSCREEN, "Game Boy", false, &gameBoyFormat, "No Game Boy games in the folder roms", "This is not a Game Boy game", "This kind of cartridge does not work yet", createGameBoy};
