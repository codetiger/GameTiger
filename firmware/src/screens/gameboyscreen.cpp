#include "screens/gameboyscreen.h"

#include <stdio.h>
#include <stdlib.h>

#include "drivers/keyboard.h"
#include "engine/assets.h"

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

void gb_load_palette(struct gb_s *gb) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;

    uint8_t checksum = gb_colour_hash(gb);
    printf("Game Hash: %X\n", checksum);
    // Indexed by the pixel value of the emulator: layer in bits 4 and 5, shade in bits 0 and 1
    p->palette = new Color[0x34];

    switch(checksum) {
    	/* Balloon Kid (USA, Europe) */
        /* Tetris Blast (USA, Europe) */
        case 0x71:
        case 0xFF: {
            const uint32_t palette[3][4] = {
                { 0xFFFFFF, 0xFF9C00, 0xFF0000, 0x000000 }, /* OBJ0 */
                { 0xFFFFFF, 0xFF9C00, 0xFF0000, 0x000000 }, /* OBJ1 */
                { 0xFFFFFF, 0xFF9C00, 0xFF0000, 0x000000 }  /* BG */
            };
            for(uint8_t obj = 0; obj < 3; obj++)
                for(uint8_t layer = 0; layer < 4; layer++)
                    p->palette[(obj << 4) + layer] = Color(palette[obj][layer]);
            break;
        }

        /* Hoshi no Kirby */
        /* Kirby no Block Ball */
        /* Kirby's Block Ball */
        /* Kirby's Dream Land */
        case 0x27:
        case 0x49:
        case 0x5C:
        case 0xB3: {
            const uint32_t palette[3][4] = {
                { 0xFF6352, 0xD60000, 0x630000, 0x000000 }, /* OBJ0 */
                { 0x0000FF, 0xFFFFFF, 0xFFFF7B, 0x0084FF }, /* OBJ1 */
                { 0xA59CFF, 0xFFFF00, 0x006300, 0x000000 }  /* BG */
            };
            for(uint8_t obj = 0; obj < 3; obj++)
                for(uint8_t layer = 0; layer < 4; layer++)
                    p->palette[(obj << 4) + layer] = Color(palette[obj][layer]);
            break;
        }

        /* Qix */
        /* Tetris 2 */
        /* Tetris Flash */
        case 0x0D:
        case 0x69:
        case 0xF2: {
            const uint32_t palette[3][4] = {
                { 0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000 }, /* OBJ0 */
                { 0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000 }, /* OBJ1 */
                { 0xFFFFFF, 0x5ABDFF, 0xFF0000, 0x0000FF }  /* BG */
            };
            for(uint8_t obj = 0; obj < 3; obj++)
                for(uint8_t layer = 0; layer < 4; layer++)
                    p->palette[(obj << 4) + layer] = Color(palette[obj][layer]);
            break;
        }

        /* Pocket Monsters - Pikachu */
        /* Tetris */
        case 0x15:
        case 0xDB: {
            const uint32_t palette[3][4] = {
                { 0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000 }, /* OBJ0 */
                { 0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000 }, /* OBJ1 */
                { 0xFFFFFF, 0xFFFF00, 0xFF0000, 0x000000 }  /* BG */
            };
            for(uint8_t obj = 0; obj < 3; obj++)
                for(uint8_t layer = 0; layer < 4; layer++)
                    p->palette[(obj << 4) + layer] = Color(palette[obj][layer]);
            break;
        }

        /* Super Mario Land 2 */
        case 0xC9: {
            const uint32_t palette[3][4] = {
                { 0xFFFFFF, 0xFF7300, 0x944200, 0x000000 }, /* OBJ0 */
                { 0xFFFFFF, 0x63A5FF, 0x0000FF, 0x000000 }, /* OBJ1 */
                { 0xFFFFCE, 0x63EFEF, 0x9C8431, 0x5A5A5A }  /* BG */
            };
            for(uint8_t obj = 0; obj < 3; obj++)
                for(uint8_t layer = 0; layer < 4; layer++)
                    p->palette[(obj << 4) + layer] = Color(palette[obj][layer]);
            break;
        }

        /* Metroid II - Return of Samus  */
        case 0x46: {
            const uint32_t palette[3][4] = {
                { 0xFFFF00, 0xFF0000, 0x630000, 0x000000 }, /* OBJ0 */
                { 0xFFFFFF, 0x7BFF31, 0x008400, 0x000000 }, /* OBJ1 */
                { 0xFFFFFF, 0x63A5FF, 0x0000FF, 0x000000 }  /* BG */
            };
            for(uint8_t obj = 0; obj < 3; obj++)
                for(uint8_t layer = 0; layer < 4; layer++)
                    p->palette[(obj << 4) + layer] = Color(palette[obj][layer]);
            break;
        }

        default: {
            const uint32_t palette[3][4] = {
                { 0xFFFFFF, 0x7BFF31, 0x008400, 0x000000 }, /* OBJ0 */
                { 0xFFFFFF, 0x7BFF31, 0x008400, 0x000000 }, /* OBJ1 */
                { 0xFFFFFF, 0x7BFF31, 0x008400, 0x000000 }  /* BG */
            };
            for(uint8_t obj = 0; obj < 3; obj++)
                for(uint8_t layer = 0; layer < 4; layer++)
                    p->palette[(obj << 4) + layer] = Color(palette[obj][layer]);
            break;
        }
    }
}

uint8_t __not_in_flash_func(gb_rom_read)(struct gb_s *gb, const uint_fast32_t addr) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    return p->rom[addr];
}

uint8_t __not_in_flash_func(gb_cart_ram_read)(struct gb_s *gb, const uint_fast32_t addr) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
    return p->cart_ram[addr];
}

void gb_cart_ram_write(struct gb_s *gb, const uint_fast32_t addr, const uint8_t val) {
    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
	p->cart_ram[addr] = val;
}

void gb_error(struct gb_s *gb, const enum gb_error_e gb_err, const uint16_t addr) {
	const char* gb_err_str[GB_INVALID_MAX] = {
		"UNKNOWN",
		"INVALID OPCODE",
		"INVALID READ",
		"INVALID WRITE",
		"HALT FOREVER"
	};
	printf("Error %d occurred: %s at %04X\n. Exiting.\n", gb_err, gb_err_str[gb_err], addr);

    GameBoyScreen* p = (GameBoyScreen*)gb->direct.priv;
	/* Free memory and then exit. */
	free(p->cart_ram);
	exit(EXIT_FAILURE);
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
    : Screen(ScreenEnum::GAMEBOYSCREEN, rcb, hscb, option) {
    printf("[GameBoyScreen] loading...\n");

    if(option == 1)
        this->rom = (uint8_t*)matrixrain_gb;

    this->gb_ptr = new gb_s();
    this->display = NULL;
    this->cart_ram = NULL;
    this->palette = NULL;
    this->errorText = NULL;
    this->exitHoldTime = 0;

    enum gb_init_error_e ret = gb_init((gb_s*)this->gb_ptr, &gb_rom_read, &gb_cart_ram_read, &gb_cart_ram_write, &gb_error, this);
	if(ret != GB_INIT_NO_ERROR) {
		printf("Error: %d\n", ret);
		this->fail("This game is not supported");
		return;
	}

    uint32_t cart_ram_size = gb_get_save_size((gb_s*)this->gb_ptr);
    printf("[GameBoyScreen] cart_ram_size: %lu\n", (unsigned long)cart_ram_size);
    if(cart_ram_size > 0) {
        // Leave some memory for the emulator's own small allocations
        if(cart_ram_size + 2 * 1024 > getFreeMemory()) {
            this->fail("Not enough memory for this game");
            return;
        }
        this->cart_ram = (uint8_t*)calloc(cart_ram_size, 1);
    }

    gb_init_lcd((gb_s*)this->gb_ptr, &lcd_draw_line);
    gb_load_palette((gb_s*)this->gb_ptr);
    printf("[GameBoyScreen] Done\n");
}

// Shows the text instead of running the game
void GameBoyScreen::fail(const char *text) {
    printf("[GameBoyScreen] %s\n", text);
    this->errorText = text;
    delete (gb_s*)this->gb_ptr;
    this->gb_ptr = NULL;
}

GameBoyScreen::~GameBoyScreen() {
    if(this->display != NULL)
        this->display->setActiveColumns(0, DISPLAY_WIDTH);
    if(this->gb_ptr) {
        delete (gb_s*)this->gb_ptr;
        this->gb_ptr = NULL;
    }
    free(this->cart_ram);
    delete[] this->palette;
    // rom points at a static array, so it is not freed
}

void GameBoyScreen::update(uint16_t deltaTimeMS) {
    // uint16_t timeDiff = getTimeDiffMS(this->lastUpdate);
    // if(timeDiff > 20) {
    //     this->lastUpdate = getTime();
    // }
    if(this->gb_ptr == NULL)
        return;

    // The emulator clears the bit of a pressed button
    auto &joypad = ((gb_s*)this->gb_ptr)->direct.joypad_bits;
    if(joypad.start == 0 && joypad.select == 0) {
        this->exitHoldTime += deltaTimeMS;
        if(this->exitHoldTime >= EXIT_HOLD_MS) {
            this->returnCallBack(this->screenId, this->option);
            return;
        }
    } else
        this->exitHoldTime = 0;

    gb_run_frame((gb_s*)this->gb_ptr);

    // if(!((gb_s*)this->gb_ptr)->direct.frame_skip) {
    //     audio_callback(NULL, (int16_t*)audioStream, AUDIO_BUFFER_SIZE_BYTES);
    //     int id = audio_play_once((uint8_t*)audioStream, AUDIO_BUFFER_SIZE_BYTES);
    //     if (id >= 0) 
    //         audio_source_set_volume(id, 1024);
    // }
}

void GameBoyScreen::draw(Display *display) {
    if(this->errorText != NULL) {
        display->clear(BLACKCOLOR);
        uint16_t width = alphanumfont.getTextWidth(this->errorText);
        alphanumfont.drawText(display, this->errorText, Vec2((DISPLAY_WIDTH - width)/2, 112));
        return;
    }
    if(this->display == NULL) {
        display->clear(BLACKCOLOR);
        display->setActiveColumns(PICTURE_X, PICTURE_WIDTH);
        this->display = display;
    }
}

void GameBoyScreen::keyPressed(uint8_t key) {
    if(this->gb_ptr == NULL) {
        if(key == KEY_SELECT)
            this->returnCallBack(this->screenId, this->option);
        return;
    }

    if(key == KEY_START)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.start = 0;
    else if(key == KEY_SELECT)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.select = 0;
    else if(key == KEY_UP)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.up = 0;
    else if(key == KEY_DOWN)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.down = 0;
    else if(key == KEY_LEFT)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.left = 0;
    else if(key == KEY_RIGHT)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.right = 0;
    else if(key == KEY_A)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.a = 0;
    else if(key == KEY_B)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.b = 0;
}

void GameBoyScreen::keyReleased(uint8_t key) {
    if(this->gb_ptr == NULL)
        return;

    if(key == KEY_START)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.start = 1;
    else if(key == KEY_SELECT)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.select = 1;
    else if(key == KEY_UP)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.up = 1;
    else if(key == KEY_DOWN)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.down = 1;
    else if(key == KEY_LEFT)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.left = 1;
    else if(key == KEY_RIGHT)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.right = 1;
    else if(key == KEY_A)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.a = 1;
    else if(key == KEY_B)
        ((gb_s*)this->gb_ptr)->direct.joypad_bits.b = 1;
}
