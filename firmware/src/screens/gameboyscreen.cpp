#include "screens/gameboyscreen.h"

#include <stdio.h>
#include <stdlib.h>

#include "drivers/keyboard.h"
#include "engine/text.h"

// Hold Start and Select this long to return to the menu
#define EXIT_HOLD_MS 1000

#define ENABLE_SOUND 0
#define ENABLE_LCD 1

// Run the busiest parts of the emulator from RAM, as the flash is slow
#include "pico/platform.h"
struct gb_s;
void __not_in_flash("gb") __gb_step_cpu(struct gb_s *gb);
void __not_in_flash("gb") __gb_draw_line(struct gb_s *gb);
#include "peanut-gb/peanut_gb.h"

#define PICTURE_X 16
#define PICTURE_WIDTH 267

#include "screens/gbgames/demo.h"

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

uint8_t __not_in_flash_func(gb_rom_read)(struct gb_s *gb, const uint_fast32_t addr) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    return p->rom[addr];
}

uint8_t __not_in_flash_func(gb_cart_ram_read)(struct gb_s *gb, const uint_fast32_t addr) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    return p->cartRam[addr];
}

void gb_cart_ram_write(struct gb_s *gb, const uint_fast32_t addr, const uint8_t val) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    p->cartRam[addr] = val;
}

// The emulator must not continue after an error, so this does not return
void gb_error(struct gb_s *gb, const enum gb_error_e error, const uint16_t addr) {
    static const char *names[GB_INVALID_MAX] = {"unknown", "invalid opcode", "invalid read", "invalid write", "halt forever"};
    printf("[GameBoyScreen] Error %d (%s) at %04X\n", error, names[error], addr);

    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    longjmp(p->errorExit, 1);
}

// The 160x144 picture is scaled by 5/3 to fill the height of the display
void __not_in_flash_func(lcd_draw_line)(struct gb_s *gb, const uint8_t pixels[160], const uint_fast8_t line) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    if(!p || !p->display)
        return;

    // The line is drawn to one or two rows
    uint8_t row = line * 5 / 3;
    uint8_t nextRow = (line + 1) * 5 / 3;

    // Every three pixels become five
    Color *start = p->display->getRow(row) + PICTURE_X;
    Color *dest = start;
    const Color *palette = p->palette;
    const uint8_t *end = pixels + 159;
    for(const uint8_t *src = pixels; src < end; src += 3, dest += 5) {
        dest[0] = dest[1] = palette[src[0] & 0x33];
        dest[2] = dest[3] = palette[src[1] & 0x33];
        dest[4] = palette[src[2] & 0x33];
    }
    dest[0] = dest[1] = palette[*end & 0x33];

    if(nextRow > row + 1)
        p->display->drawBitmapRow(Vec2(PICTURE_X, row + 1), PICTURE_WIDTH, start);
}

GameBoyScreen::GameBoyScreen(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option)
    : Screen(ScreenEnum::GAMEBOYSCREEN, rcb, hscb, option), rom(matrixrain_gb) {
    printf("[GameBoyScreen] loading...\n");
    this->gb = new gb_s();

    enum gb_init_error_e ret = gb_init(this->gb, &gb_rom_read, &gb_cart_ram_read, &gb_cart_ram_write, &gb_error, this);
    if(ret != GB_INIT_NO_ERROR) {
        printf("Error: %d\n", ret);
        this->fail("This game is not supported");
        return;
    }

    uint32_t cartRamSize = gb_get_save_size(this->gb);
    printf("[GameBoyScreen] Cartridge memory: %lu\n", (unsigned long)cartRamSize);
    if(cartRamSize > 0) {
        // Leave some memory for the emulator's own small allocations
        if(cartRamSize + 2 * 1024 > getFreeMemory()) {
            this->fail("Not enough memory for this game");
            return;
        }
        this->cartRam = (uint8_t*)calloc(cartRamSize, 1);
    }

    gb_init_lcd(this->gb, &lcd_draw_line);
    this->loadPalette();
    printf("[GameBoyScreen] Done\n");
}

// Shows the text instead of running the game
void GameBoyScreen::fail(const char *text) {
    printf("[GameBoyScreen] %s\n", text);
    this->errorText = text;
    delete this->gb;
    this->gb = NULL;
    if(this->display != NULL)
        this->display->setActiveColumns(0, DISPLAY_WIDTH);
}

GameBoyScreen::~GameBoyScreen() {
    if(this->display != NULL)
        this->display->setActiveColumns(0, DISPLAY_WIDTH);
    delete this->gb;
    free(this->cartRam);
}

void GameBoyScreen::update(uint16_t deltaTimeMS) {
    if(this->gb == NULL)
        return;

    // The emulator clears the bit of a pressed button
    auto &joypad = this->gb->direct.joypad_bits;
    if(joypad.start == 0 && joypad.select == 0) {
        this->exitHoldTime += deltaTimeMS;
        if(this->exitHoldTime >= EXIT_HOLD_MS) {
            this->returnCallBack(this->screenId, this->option);
            return;
        }
    } else
        this->exitHoldTime = 0;

    if(setjmp(this->errorExit) == 0)
        gb_run_frame(this->gb);
    else
        this->fail("The game has crashed");
}

void GameBoyScreen::draw(Display *display) {
    if(this->errorText != NULL) {
        display->clear(BLACKCOLOR);
        drawTextCentered(display, this->errorText, 100);
        drawTextCentered(display, "Press Select to go back", 124);
        return;
    }
    if(this->display == NULL) {
        display->clear(BLACKCOLOR);
        display->setActiveColumns(PICTURE_X, PICTURE_WIDTH);
        this->display = display;
    }
    // The emulator only draws the picture, so remove the old battery icon next to it
    const int right = PICTURE_X + PICTURE_WIDTH;
    display->fillRect(Rect2(right, 0, DISPLAY_WIDTH - right, 24), BLACKCOLOR);
}

// Bits of the emulator's joypad, indexed by key id
static const uint8_t joypadBits[KEY_COUNT] = {0x40, 0x80, 0x20, 0x10, 0x01, 0x02, 0x08, 0x04};

void GameBoyScreen::keyPressed(uint8_t key) {
    if(this->gb != NULL)
        this->gb->direct.joypad &= ~joypadBits[key];
    else if(key == KEY_SELECT)
        this->returnCallBack(this->screenId, this->option);
}

void GameBoyScreen::keyReleased(uint8_t key) {
    if(this->gb != NULL)
        this->gb->direct.joypad |= joypadBits[key];
}
