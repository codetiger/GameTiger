// The keys of the console, sent to Doom as the ones of a keyboard. What they do depends on
// whether a menu is open.
//
// In the game: the arrows walk and turn, A shoots, and B opens doors. While B is held, the
// arrows run and step aside. Select chooses the next weapon. With Select held, B shows the
// map, and Left and Right choose a weapon. Select alone, held longer, leaves the game.

#include "gametiger.h"

#include "hardware/gpio.h"
#include "hardware/clocks.h"
#include "hardware/structs/watchdog.h"
#include "hardware/vreg.h"
#include "pico/stdlib.h"

#include "applink.h"
#include "hardware/watchdog.h"
#include "d_event.h"
#include "doomkeys.h"
#include "doomtype.h"
#include "doom/doomstat.h"
#include "m_controls.h"

enum {UP, DOWN, LEFT, RIGHT, A, B, START, SELECT, KEYS};
static const uint8_t pins[KEYS] = {KEY_UP_PIN, KEY_DOWN_PIN, KEY_LEFT_PIN, KEY_RIGHT_PIN, KEY_A_PIN, KEY_B_PIN, KEY_START_PIN, KEY_SELECT_PIN};

#define DEBOUNCE_US (8 * 1000)
#define LEAVE_US (1200 * 1000)

uint32_t gt_volume = 256;

void gt_init(void) {
    // As in the firmware. The note is only valid for one start.
    if (watchdog_hw->scratch[0] == APP_NOTE_START || watchdog_hw->scratch[0] == 0)
        gt_volume = watchdog_hw->scratch[1] <= 256 ? watchdog_hw->scratch[1] : 256;
    vreg_set_voltage(VREG_VOLTAGE_1_20);
    busy_wait_ms(1);
    set_sys_clock_khz(266 * 1000, true);
    // The display needs a faster clock than the usual 48 MHz
    clock_configure(clk_peri, 0, CLOCKS_CLK_PERI_CTRL_AUXSRC_VALUE_CLK_SYS, clock_get_hz(clk_sys), clock_get_hz(clk_sys));
    for (int i = 0; i < KEYS; i++) {
        gpio_init(pins[i]);
        gpio_pull_up(pins[i]);
    }
}

void gt_leave(void) {
    watchdog_hw->scratch[0] = APP_NOTE_RETURNED;
    watchdog_hw->scratch[1] = 0;
    watchdog_reboot(0, 0, 0);
    while (1)
        tight_loop_contents();
}

static void post(int key, bool isDown) {
    event_t event = {0};
    event.type = isDown ? ev_keydown : ev_keyup;
    event.data1 = key;
    event.data2 = isDown ? key : 0;
    D_PostEvent(&event);
}

static void press(int key) {
    post(key, true);
    post(key, false);
}

// The keys that Doom believes are down, for each key of the console
static int held[KEYS][3];

static void hold(int key, int first, int second, int third) {
    held[key][0] = first;
    held[key][1] = second;
    held[key][2] = third;
    for (int i = 0; i < 3; i++)
        if (held[key][i] != 0)
            post(held[key][i], true);
}

static void release(int key) {
    for (int i = 0; i < 3; i++) {
        if (held[key][i] != 0)
            post(held[key][i], false);
        held[key][i] = 0;
    }
}

static int findWeapon(int direction) {
    const player_t *player = &players[consoleplayer];
    int weapon = player->pendingweapon != wp_nochange ? player->pendingweapon : player->readyweapon;
    for (int i = 0; i < NUMWEAPONS; i++) {
        weapon = (weapon + direction + NUMWEAPONS) % NUMWEAPONS;
        if (weapon == wp_chainsaw || !player->weaponowned[weapon])
            continue; // The key 1 chooses the chainsaw or the fist
        const int ammo = weaponinfo[weapon].ammo;
        if (ammo == am_noammo || player->ammo[ammo] > 0)
            break;
    }
    return weapon;
}

static void chooseWeapon(int direction) {
    if (gamestate == GS_LEVEL && !demoplayback)
        press('1' + findWeapon(direction));
}

extern int messageToPrint;
extern boolean messageNeedsInput;

static void keyPressed(int key, bool isMenu, bool withSelect) {
    if (key == START) {
        press(KEY_ESCAPE);
    } else if (isMenu) {
        static const int menuKeys[KEYS] = {KEY_UPARROW, KEY_DOWNARROW, KEY_LEFTARROW, KEY_RIGHTARROW, KEY_ENTER, KEY_BACKSPACE, 0, 0};
        extern isb_int8_t stringEntry;
        if (messageToPrint && messageNeedsInput && (key == A || key == B))
            press(key == A ? key_menu_confirm : key_menu_abort);
        else if (stringEntry)
            press(key == A ? KEY_ENTER : key == B ? KEY_ESCAPE : 0);
        else if (menuKeys[key] != 0)
            press(menuKeys[key]);
    } else if (withSelect && (key == LEFT || key == RIGHT)) {
        chooseWeapon(key == LEFT ? -1 : 1);
    } else if (withSelect && key == B) {
        press(key_map_toggle);
    } else switch (key) {
        case UP: hold(key, key_up, 0, 0); break;
        case DOWN: hold(key, key_down, 0, 0); break;
        case LEFT: hold(key, key_left, 0, 0); break;
        case RIGHT: hold(key, key_right, 0, 0); break;
        // The title and the pages between levels go on with any key
        case A: hold(key, key_fire, gamestate != GS_LEVEL || demoplayback ? KEY_ENTER : 0, 0); break;
        case B: hold(key, key_use, key_speed, key_strafe); break;
    }
}

void gt_input_poll(void) {
    static bool isDown[KEYS], wasUsed, wasReleased;
    static uint32_t changeTime[KEYS];
    const uint32_t now = time_us_32();
    const bool isMenu = menuactive || messageToPrint;
    for (int key = 0; key < KEYS; key++) {
        const bool down = !gpio_get(pins[key]);
        if (down == isDown[key] || now - changeTime[key] < DEBOUNCE_US)
            continue;
        isDown[key] = down;
        changeTime[key] = now;
        if (key == SELECT) {
            // Only a short press on its own counts, and not the one that is still down
            // from starting the game
            if (down)
                wasUsed = false;
            else if (!wasUsed && wasReleased && !isMenu)
                chooseWeapon(1);
            wasReleased = true;
        } else if (down) {
            wasUsed = true;
            keyPressed(key, isMenu, isDown[SELECT]);
        } else
            release(key);
    }
    if (!isDown[SELECT])
        wasReleased = true;
    else if (!wasUsed && wasReleased && now - changeTime[SELECT] > LEAVE_US)
        gt_leave();
}
