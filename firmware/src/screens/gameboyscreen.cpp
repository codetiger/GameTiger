#include "screens/gameboyscreen.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "drivers/checksum.h"
#include "drivers/keyboard.h"
#include "engine/cardsave.h"
#include "engine/crc32.h"
#include "engine/gamesave.h"
#include "engine/storage.h"
#include "engine/text.h"

// Hold Select this long to return to the menu
#define EXIT_HOLD_MS 1500

// Save once a game has not changed its save memory for this long. Some games
// change it all the time, so do not wait forever.
#define SAVE_QUIET_MS 1000
#define SAVE_LIMIT_MS 60000

// Memory to leave for small allocations
#define SPARE_MEMORY (2 * 1024)

#define ENABLE_SOUND 0
#define ENABLE_LCD 1

// Run the busiest parts of the emulator from RAM, as the flash is slow. The linker
// script in linker/ does the same for the jump table of the instructions.
#include "pico/platform.h"
struct gb_s;
void __not_in_flash("gb") __gb_step_cpu_x(struct gb_s *gb);
void __not_in_flash("gb") __gb_draw_line(struct gb_s *gb);
void __not_in_flash("gb") __gb_draw_tiles(struct gb_s *gb, uint8_t *dest, uint_fast16_t map, uint_fast8_t column, uint_fast8_t count, uint_fast8_t row);
uint8_t __not_in_flash("gb") __gb_read(struct gb_s *gb, uint16_t addr);
void __not_in_flash("gb") __gb_write(struct gb_s *gb, uint_fast16_t addr, uint8_t val);
#define WALNUT_GB_FAST_DATA __not_in_flash("gbdata")
#include "walnut-cgb/walnut_cgb.h"

// Leaves 40 columns on the right for the battery icon
#define PICTURE_X 13
#define PICTURE_WIDTH 267

#include "screens/gbgames/colortest.h"
#include "screens/gbgames/demo.h"

// In the order of the options in registry.cpp, after the one for the SD card
#define FIRST_GAME_OPTION 2
static const uint8_t *const games[] = {matrixrain_gb, colortest_gbc};
#define GAME_COUNT (sizeof(games) / sizeof(games[0]))

// Position in a ROM of the flag of games that use the Game Boy Color
#define ROM_COLOR_FLAG 0x143
#define ROM_CARTRIDGE_TYPE 0x147
// From the title to the checksum, which differ between all games
#define ROM_ID_START 0x134
#define ROM_ID_END 0x150

struct GamePalette {
    uint8_t hash; // Of the title of the game
    uint32_t colors[3][4]; // OBJ0, OBJ1 and background
};

static const GamePalette gamePalettes[] = {
    // Balloon Kid (USA, Europe), Tetris Blast (USA, Europe)
    {0x71, {{0xFFFFFF, 0xFF9C00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFF9C00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFF9C00, 0xFF0000, 0x000000}}},
    {0xFF, {{0xFFFFFF, 0xFF9C00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFF9C00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFF9C00, 0xFF0000, 0x000000}}},
    // Hoshi no Kirby, Kirby no Block Ball, Kirby's Block Ball, Kirby's Dream Land
    {0x27, {{0xFF6352, 0xD60000, 0x630000, 0x000000}, {0x0000FF, 0xFFFFFF, 0xFFFF7B, 0x0084FF}, {0xA59CFF, 0xFFFF00, 0x006300, 0x000000}}},
    {0x49, {{0xFF6352, 0xD60000, 0x630000, 0x000000}, {0x0000FF, 0xFFFFFF, 0xFFFF7B, 0x0084FF}, {0xA59CFF, 0xFFFF00, 0x006300, 0x000000}}},
    {0x5C, {{0xFF6352, 0xD60000, 0x630000, 0x000000}, {0x0000FF, 0xFFFFFF, 0xFFFF7B, 0x0084FF}, {0xA59CFF, 0xFFFF00, 0x006300, 0x000000}}},
    {0xB3, {{0xFF6352, 0xD60000, 0x630000, 0x000000}, {0x0000FF, 0xFFFFFF, 0xFFFF7B, 0x0084FF}, {0xA59CFF, 0xFFFF00, 0x006300, 0x000000}}},
    // Qix, Tetris 2, Tetris Flash
    {0x0D, {{0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0x5ABDFF, 0xFF0000, 0x0000FF}}},
    {0x69, {{0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0x5ABDFF, 0xFF0000, 0x0000FF}}},
    {0xF2, {{0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0x5ABDFF, 0xFF0000, 0x0000FF}}},
    // Pocket Monsters - Pikachu, Tetris
    {0x15, {{0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}}},
    {0xDB, {{0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}, {0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000}}},
    // Super Mario Land 2
    {0xC9, {{0xFFFFFF, 0xFF7300, 0x944200, 0x000000}, {0xFFFFFF, 0x63A5FF, 0x0000FF, 0x000000}, {0xFFFFCE, 0x63EFEF, 0x9C8431, 0x5A5A5A}}},
    // Metroid II - Return of Samus
    {0x46, {{0xFFFF00, 0xFF0000, 0x630000, 0x000000}, {0xFFFFFF, 0x7BFF31, 0x008400, 0x000000}, {0xFFFFFF, 0x63A5FF, 0x0000FF, 0x000000}}},
};
static const uint32_t defaultColors[3][4] = {{0xFFFFFF, 0x7BFF31, 0x008400, 0x000000}, {0xFFFFFF, 0x7BFF31, 0x008400, 0x000000}, {0xFFFFFF, 0x7BFF31, 0x008400, 0x000000}};

void GameBoyScreen::loadPalette() {
    uint8_t hash = gb_colour_hash(this->gb);
    printf("Game Hash: %X\n", hash);

    const uint32_t (*colors)[4] = defaultColors;
    for (const GamePalette &game : gamePalettes)
        if(game.hash == hash)
            colors = game.colors;
    for (int layer = 0; layer < 3; layer++)
        for (int shade = 0; shade < 4; shade++)
            this->palette[(layer << 4) + shade] = Color(colors[layer][shade]);
}

uint8_t gb_rom_read(struct gb_s *gb, const uint_fast32_t addr) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    return p->rom[addr];
}

// The emulator does not use these with the settings in walnut_cgb.h
static uint16_t gb_rom_read_16bit(struct gb_s *gb, const uint_fast32_t addr) {
    return gb_rom_read(gb, addr) | gb_rom_read(gb, addr + 1) << 8;
}

static uint32_t gb_rom_read_32bit(struct gb_s *gb, const uint_fast32_t addr) {
    return gb_rom_read_16bit(gb, addr) | (uint32_t)gb_rom_read_16bit(gb, addr + 2) << 16;
}

uint8_t __not_in_flash_func(gb_cart_ram_read)(struct gb_s *gb, const uint_fast32_t addr) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    return p->cartRam[addr];
}

void gb_cart_ram_write(struct gb_s *gb, const uint_fast32_t addr, const uint8_t val) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    if(p->cartRam[addr] != val) {
        p->cartRam[addr] = val;
        p->cartRamChanged = true;
    }
}

// The emulator must not continue after an error, so this does not return
void gb_error(struct gb_s *gb, const enum gb_error_e error, const uint16_t addr) {
    static const char *names[GB_INVALID_MAX] = {"unknown", "invalid opcode", "invalid read", "invalid write", "halt forever"};
    printf("[GameBoyScreen] Error %d (%s) at %04X\n", error, names[error], addr);

    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    longjmp(p->errorExit, 1);
}

// The 160x144 picture is scaled by 5/3 to fill the height of the display. This
// scales the width, and the display repeats lines.
void __not_in_flash_func(lcd_draw_line)(struct gb_s *gb, const uint8_t pixels[160], const uint_fast8_t line) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    if(!p || !p->display)
        return;

    // Every three pixels become five
    Color *dest = p->display->getLine(line);
    const Color *palette = p->palette;
    uint8_t mask = 0x33;
    if(gb->cgb.cgbMode) {
        // The game sets these colors, which are in the format of the display
        static_assert(sizeof(Color) == sizeof(gb->cgb.fixPalette[0]));
        palette = (const Color*)gb->cgb.fixPalette;
        mask = 0x3f;
    }
    const uint8_t *end = pixels + 159;
    for(const uint8_t *src = pixels; src < end; src += 3, dest += 5) {
        dest[0] = dest[1] = palette[src[0] & mask];
        dest[2] = dest[3] = palette[src[1] & mask];
        dest[4] = palette[src[2] & mask];
    }
    dest[0] = dest[1] = palette[*end & mask];
}

GameBoyScreen::GameBoyScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : GameBoyScreen(rcb, hscb, option, games[option >= FIRST_GAME_OPTION && option < FIRST_GAME_OPTION + GAME_COUNT ? option - FIRST_GAME_OPTION : 0], NULL) {
}

GameBoyScreen::GameBoyScreen(ReturnCallback rcb, HighScoreCallback hscb, uint8_t option, const uint8_t *rom, const char *savePath)
    : Screen(ScreenEnum::GAMEBOYSCREEN, rcb, hscb, option), rom(rom) {
    if(savePath != NULL) {
        this->savePath = new char[strlen(savePath) + 1];
        strcpy(this->savePath, savePath);
    }
}

static bool isClockType(uint8_t type) {
    return type == 0x0f || type == 0x10;
}

static bool isBatteryType(uint8_t type) {
    return isClockType(type) || type == 0x03 || type == 0x06 || type == 0x09 || type == 0x13 || type == 0x1b || type == 0x1e;
}

static uint32_t getGameId(const uint8_t *rom) {
    return crc32(&rom[ROM_ID_START], ROM_ID_END - ROM_ID_START);
}

// Returns memory filled with zeros, or NULL if there is not enough
uint8_t *GameBoyScreen::allocate(size_t size) {
    if(size + SPARE_MEMORY <= getFreeMemory()) {
        uint8_t *block = (uint8_t*)calloc(size, 1);
        this->heapBlocks[this->heapBlockCount++] = block;
        return block;
    }
    if(size > this->pictureFreeSize)
        return NULL;
    uint8_t *block = this->pictureMemory;
    this->pictureMemory += size;
    this->pictureFreeSize -= size;
    memset(block, 0, size);
    return block;
}

// Starts the game. It uses the part of the frame buffer that its picture does not
// need, so this has to wait for the display.
void GameBoyScreen::load(Display *display) {
    printf("[GameBoyScreen] loading...\n");
    this->display = display;
    this->pictureMemory = display->startPicture(PICTURE_X, PICTURE_WIDTH, LCD_HEIGHT, &this->pictureFreeSize);

    bool color = this->rom[ROM_COLOR_FLAG] & 0x80;
    size_t wramSize = color ? WRAM_SIZE : 0x2000;
    size_t vramSize = color ? VRAM_SIZE : 0x2000;
    if(sizeof(gb_s) + SPARE_MEMORY > getFreeMemory()) {
        this->fail("Not enough memory for this game");
        return;
    }
    this->gb = new gb_s();
    this->gb->wram = this->allocate(wramSize);
    this->gb->vram = this->allocate(vramSize);
    if(this->gb->wram == NULL || this->gb->vram == NULL) {
        this->fail("Not enough memory for this game");
        return;
    }

    enum gb_init_error_e ret = gb_init(this->gb, &gb_rom_read, &gb_rom_read_16bit, &gb_rom_read_32bit, &gb_cart_ram_read, &gb_cart_ram_write, &gb_error, this);
    if(ret != GB_INIT_NO_ERROR) {
        printf("Error: %d\n", ret);
        this->fail("This game is not supported");
        return;
    }

    size_t cartRamSize;
    if(gb_get_save_size_s(this->gb, &cartRamSize) != 0) {
        this->fail("This game is not supported");
        return;
    }
    // The emulator addresses at least one bank of memory
    if(cartRamSize > 0 && cartRamSize < CRAM_BANK_SIZE)
        cartRamSize = CRAM_BANK_SIZE;
    printf("[GameBoyScreen] Cartridge memory: %lu\n", (unsigned long)cartRamSize);
    if(cartRamSize > 0) {
        this->cartRam = this->allocate(cartRamSize);
        if(this->cartRam == NULL) {
            this->fail("Not enough memory for this game");
            return;
        }
        this->cartRamSize = cartRamSize;
        this->loadSave();
        if(this->errorText != NULL)
            return;
    }

    this->gb->rom = this->rom;
    gb_update_pages(this->gb);
    gb_init_lcd(this->gb, &lcd_draw_line);
    if(!color)
        this->loadPalette();
    printf("[GameBoyScreen] Done\n");
}

void GameBoyScreen::loadSave() {
    const uint8_t type = this->rom[ROM_CARTRIDGE_TYPE];
    this->hasClock = isClockType(type);
    this->hasBattery = isBatteryType(type);
    if(!this->hasBattery)
        return;
    this->gameId = getGameId(this->rom);
    static_assert(sizeof(this->gb->rtc_real.bytes) == GAME_CLOCK_SIZE);
    if(this->savePath == NULL)
        loadGameSave(this->gameId, this->cartRam, this->cartRamSize, this->gb->rtc_real.bytes);
    else if(!this->loadSaveFile())
        // Starting without the save would replace it
        this->fail("Cannot read the save of this game");
}

// The flash only has a save if it is newer than the one on the card. Either the card
// failed, or older firmware wrote it. Then it moves to the card.
bool GameBoyScreen::loadSaveFile() {
    uint8_t *clock = this->hasClock ? this->gb->rtc_real.bytes : NULL;
    CardSaveResult result = loadCardSave(this->savePath, this->cartRam, this->cartRamSize, clock);
    if(result == CARD_SAVE_ERROR)
        return false;
    uint32_t fileChecksum = fastCrc32(this->cartRam, this->cartRamSize);
    if(!loadGameSave(this->gameId, this->cartRam, this->cartRamSize, this->gb->rtc_real.bytes))
        return true;
    // The player may have copied a different one to the card
    bool different = result == CARD_SAVE_LOADED && fastCrc32(this->cartRam, this->cartRamSize) != fileChecksum;
    if((!different || keepOldCardSave(this->savePath)) && this->storeSaveFile())
        printf("[GameBoyScreen] Moved the save to the SD card\n");
    return true;
}

bool GameBoyScreen::storeSaveFile() {
    if(!storeCardSave(this->savePath, this->cartRam, this->cartRamSize, this->hasClock ? this->gb->rtc_real.bytes : NULL))
        return false;
    deleteGameSave(this->gameId);
    return true;
}

void GameBoyScreen::save() {
    static const uint8_t noClock[GAME_CLOCK_SIZE] = {};
    // Try again with a card that was taken out and put back
    bool ok = this->savePath != NULL && (this->storeSaveFile() || (openStorage() == STORAGE_READY && this->storeSaveFile()));
    if(!ok)
        ok = storeGameSave(this->gameId, this->cartRam, this->cartRamSize, this->hasClock ? this->gb->rtc_real.bytes : noClock);
    this->saveFailed = !ok;
    this->quietTime = this->unsavedTime = 0;
}

void GameBoyScreen::updateSave(uint16_t deltaTimeMS) {
    if(!this->hasBattery || (!this->cartRamChanged && this->unsavedTime == 0))
        return;
    this->quietTime = this->cartRamChanged ? 0 : this->quietTime + deltaTimeMS;
    this->cartRamChanged = false;
    this->unsavedTime += deltaTimeMS > 0 ? deltaTimeMS : 1;
    if(this->quietTime >= SAVE_QUIET_MS || this->unsavedTime >= SAVE_LIMIT_MS)
        this->save();
}

// Shows the text instead of running the game
void GameBoyScreen::fail(const char *text) {
    printf("[GameBoyScreen] %s\n", text);
    this->errorText = text;
    this->freeMemory();
}

void GameBoyScreen::freeMemory() {
    delete this->gb;
    this->gb = NULL;
    while(this->heapBlockCount > 0)
        free(this->heapBlocks[--this->heapBlockCount]);
    this->cartRam = NULL;
    this->hasBattery = false;

    // Give back the memory of the frame buffer
    if(this->display != NULL)
        this->display->endPicture();
    this->display = NULL;
    this->pictureMemory = NULL;
    this->pictureFreeSize = 0;
}

bool GameBoyScreen::finishSave() {
    // The clock of a cartridge changes all the time
    if(this->gb != NULL && this->hasBattery && (this->cartRamChanged || this->unsavedTime > 0 || this->hasClock || this->saveFailed))
        this->save();
    this->cartRamChanged = false;
    return !this->saveFailed;
}

GameBoyScreen::~GameBoyScreen() {
    if(!this->saveFailed)
        this->finishSave();
    this->freeMemory();
    delete[] this->savePath;
}

void GameBoyScreen::update(uint16_t deltaTimeMS) {
    if(this->gb == NULL)
        return;

    // The emulator clears the bit of a pressed button
    auto &joypad = this->gb->direct.joypad_bits;
    if(joypad.select == 0) {
        this->exitHoldTime += deltaTimeMS;
        if(this->exitHoldTime >= EXIT_HOLD_MS) {
            this->returnCallBack(this->screenId, this->option);
            return;
        }
    } else
        this->exitHoldTime = 0;

    if(setjmp(this->errorExit) == 0)
        gb_run_frame(this->gb);
    else {
        // Its last changes may be wrong, so do not save them
        this->fail("The game has crashed");
        return;
    }
    this->updateSave(deltaTimeMS);
}

void GameBoyScreen::draw(Display *display) {
    if(this->gb == NULL && this->errorText == NULL)
        this->load(display);
    if(this->errorText != NULL) {
        display->clear(BLACKCOLOR);
        drawTextCentered(display, this->errorText, 100);
        drawTextCentered(display, "Press Select to go back", 124);
        return;
    }
    // The emulator only draws the picture, so remove the old battery icon next to it
    display->clear(BLACKCOLOR);
}

// Bits of the emulator's joypad, indexed by key id
static const uint8_t joypadBits[KEY_COUNT] = {0x40, 0x80, 0x20, 0x10, 0x01, 0x02, 0x08, 0x04};

void GameBoyScreen::keyPressed(uint8_t key) {
    if(this->gb != NULL)
        this->gb->direct.joypad &= ~joypadBits[key];
    else if(key == KEY_SELECT && this->errorText != NULL)
        this->returnCallBack(this->screenId, this->option);
}

void GameBoyScreen::keyReleased(uint8_t key) {
    if(this->gb != NULL)
        this->gb->direct.joypad |= joypadBits[key];
}
