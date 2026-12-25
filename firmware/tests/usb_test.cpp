// Runs the settings and the USB storage on a computer, with a simulated card and
// a simulated computer at the other end of the cable.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

#include "fatfs/ff.h"

// The test looks at the inside of the screens
#define private public
#define protected public
#include "../src/drivers/usbstorage.cpp"
#include "../src/engine/assets.cpp"
#include "../src/engine/font.cpp"
#include "../src/engine/framebuffer.cpp"
#include "../src/engine/image.cpp"
#include "../src/engine/sound.cpp"
#include "../src/engine/text.cpp"
#include "../src/engine/theme.cpp"
#include "../src/engine/tilemap.cpp"
#include "../src/screens/settingsscreen.cpp"
#include "../src/screens/usbscreen.cpp"
#undef private
#undef protected

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#include "simcard.h"

#define CARD_SECTORS 65536

// Replaces engine/common.cpp, engine/savedata.cpp and drivers/battery.cpp
timetype getTime() { return 0; }
uint16_t getTimeDiffMS(timetype start) { return 0; }
size_t getFreeMemory() { return 64 * 1024; }
static Settings settings;
const Settings &getSettings() { return settings; }
void saveSettings(const Settings &changed) { settings = changed; }
static int resets;
void resetHighScores() { resets++; }
Battery::Battery() {}
Battery &Battery::instance() { static Battery battery; return battery; }
float Battery::getVoltage() { return 4.02f; }
bool Battery::isUsbConnected() { return true; }
bool Battery::isAttached() { return true; }
bool Battery::isCharging() { return true; }

// The USB of the console
static bool connected = true;
static int reconnects, senseKey;
static uint32_t offTime;
bool tud_disconnect() { connected = false; offTime = 0; return true; }
bool tud_connect() { CHECK(!connected && offTime >= 100); connected = true; reconnects++; return true; }
bool tud_msc_set_sense(uint8_t, uint8_t key, uint8_t, uint8_t) { senseKey = key; return true; }
void sleep_ms(uint32_t ms) { offTime += ms; }

// What the SDK sends: a configuration with three interfaces
static const tusb_desc_device_t sdkDevice = {18, 1, 0x0210, 0xef, 2, 1, 64, 0x2e8a, 0x000a, 0x0100, 1, 2, 3, 1};
static const uint8_t sdkConfiguration[] = {9, 2, 36, 0, 3, 1, 0, 0x80, 125,
    9, 4, 0, 0, 0, 2, 2, 0, 4, 9, 4, 1, 0, 0, 10, 0, 0, 0, 9, 4, 2, 0, 0, 0xff, 0, 1, 5};
extern "C" const uint8_t *__real_tud_descriptor_device_cb() { return (const uint8_t*)&sdkDevice; }
extern "C" const uint8_t *__real_tud_descriptor_configuration_cb(uint8_t) { return sdkConfiguration; }

static Display display;
static std::string folder;
static int exits;
static void onReturn(int8_t, uint8_t) { exits++; }

static void show(SettingsScreen &screen, const char *name) {
    screen.draw(&display);
    if(!folder.empty())
        display.save((folder + "/usb-" + name + ".ppm").c_str());
}

static bool hasStorageInterface() {
    CHECK(connected);
    const tusb_desc_device_t *device = (const tusb_desc_device_t*)__wrap_tud_descriptor_device_cb();
    const uint8_t *data = __wrap_tud_descriptor_configuration_cb(0);
    int length = data[2] | data[3] << 8, interfaces = 0, endpoints = 0;
    bool found = false;
    CHECK(memcmp(data + 9, sdkConfiguration + 9, sizeof(sdkConfiguration) - 9) == 0);
    for (int i = 0; i < length; i += data[i]) {
        CHECK(data[i] > 0 && i + data[i] <= length);
        if(data[i + 1] == 4) {
            interfaces++;
            if(data[i + 5] == 8) {
                CHECK(data[i + 2] == 3); // The next free number
                found = true;
            }
        }
        endpoints += found && data[i + 1] == 5;
    }
    CHECK(interfaces == data[4]);
    CHECK(endpoints == (found ? 2 : 0) && device->bcdDevice == (found ? 0x0101 : 0x0100) && device->idProduct == 0x000a);
    return found;
}

// What a computer does when it finds a drive. Returns its size.
static uint32_t mount() {
    CHECK(hasStorageInterface());
    tud_mount_cb();
    if(!tud_msc_test_unit_ready_cb(0))
        return 0;
    uint32_t count;
    uint16_t size;
    tud_msc_capacity_cb(0, &count, &size);
    CHECK(size == 512);
    return count;
}

static void openUsb(SettingsScreen &screen) {
    while(screen.selectedRow != SettingsScreen::USB_STORAGE)
        screen.keyPressed(screen.selectedRow < SettingsScreen::USB_STORAGE ? KEY_DOWN : KEY_UP);
    screen.keyPressed(KEY_A);
    CHECK(screen.usbScreen != NULL);
    screen.draw(&display);
}

static void testTransfers() {
    std::vector<uint8_t> data(2048), read(2048);
    for (uint8_t &byte : data)
        byte = rand() >> 8;
    CHECK(tud_msc_write10_cb(0, 1000, 0, data.data(), 2048) == 2048 && memcmp(&card.data[1000 * 512], data.data(), 2048) == 0);
    CHECK(tud_msc_read10_cb(0, 1000, 0, read.data(), 2048) == 2048 && read == data);
    for (int i = 0; i < 20; i++)
        CHECK(tud_msc_read10_cb(0, 1000 + i * 4, 0, read.data(), 2048) == 2048 && memcmp(&card.data[(1000 + i * 4) * 512], read.data(), 2048) == 0);
    CHECK(streamOpen);
    CHECK(tud_msc_write10_cb(0, CARD_SECTORS - 1, 0, data.data(), 512) == 512 && !streamOpen);
    // Mistakes of the computer do not end the connection
    CHECK(tud_msc_read10_cb(0, CARD_SECTORS - 1, 0, read.data(), 1024) < 0 && tud_msc_write10_cb(0, 0xffffffff, 0, data.data(), 1024) < 0);
    CHECK(tud_msc_read10_cb(0, 0, 256, read.data(), 512) < 0);
    const uint8_t synchronize[16] = {0x35}, unknown[16] = {0xaa};
    CHECK(tud_msc_scsi_cb(0, synchronize, NULL, 0) == 0);
    CHECK(tud_msc_scsi_cb(0, unknown, NULL, 0) < 0 && senseKey == SCSI_SENSE_ILLEGAL_REQUEST);
    CHECK(getUsbStorageState() == USB_STORAGE_IN_USE);
}

static void testSettingKeys() {
    card.insert(CARD_NONE, 0);
    settings = Settings();
    exits = resets = 0;
    SettingsScreen screen(onReturn, NULL, 0, 1);
    for (int i = 0; i < 12; i++)
        screen.keyPressed(KEY_RIGHT);
    CHECK(screen.settings.volume == MAX_VOLUME);
    for (uint8_t key : {KEY_LEFT, KEY_DOWN, KEY_A})
        screen.keyPressed(key);
    CHECK(settings.volume == MAX_VOLUME - 1 && screen.settings.music == 0);
    screen.keyPressed(KEY_DOWN);
    screen.keyPressed(KEY_DOWN);
    CHECK(settings.music == 0 && screen.selectedRow == SettingsScreen::RESET);

    // Erasing needs a second press, and B or another row cancels it
    screen.keyPressed(KEY_A);
    show(screen, "reset");
    screen.keyPressed(KEY_B);
    CHECK(exits == 0 && screen.resetState == SettingsScreen::IDLE);
    screen.keyPressed(KEY_A);
    screen.keyPressed(KEY_UP);
    screen.keyPressed(KEY_DOWN);
    screen.keyPressed(KEY_A);
    CHECK(resets == 0);
    screen.keyPressed(KEY_A);
    CHECK(resets == 1 && screen.resetState == SettingsScreen::DONE);
    screen.draw(&display);
    screen.keyPressed(KEY_B);
    CHECK(exits == 1 && resets == 1);
    settings = Settings();
    exits = resets = 0;
}

static void testStorage() {
    card.insert(CARD_LARGE, CARD_SECTORS);
    SettingsScreen screen(onReturn, NULL, 0, 1);
    CHECK(screen.storageStatus == STORAGE_UNKNOWN_FORMAT && !hasStorageInterface());
    show(screen, "settings");

    // Also works with a card that is not formatted, as the computer can do that
    openUsb(screen);
    show(screen, "waiting");
    CHECK(mount() == CARD_SECTORS);
    show(screen, "connected");
    testTransfers();
    static uint8_t work[4096];
    MKFS_PARM format = {FM_FAT, 0, 0, 0, 0};
    CHECK(f_mkfs("", &format, work, sizeof(work)) == FR_OK);

    // Leave after ejecting it
    CHECK(tud_msc_start_stop_cb(0, 0, false, true) && !tud_msc_test_unit_ready_cb(0));
    CHECK(tud_msc_write10_cb(0, 0, 0, work, 512) < 0);
    show(screen, "ejected");
    screen.keyPressed(KEY_SELECT);
    CHECK(screen.usbScreen == NULL && !hasStorageInterface() && screen.storageStatus == STORAGE_READY && !streamAllocated);
    CHECK(tud_msc_write10_cb(0, 0, 0, work, 512) < 0 && tud_msc_read10_cb(0, 0, 0, work, 512) < 0);

    // Leaving without that needs another key
    openUsb(screen);
    CHECK(mount() == CARD_SECTORS);
    screen.keyPressed(KEY_SELECT);
    CHECK(screen.usbScreen != NULL && hasStorageInterface());
    show(screen, "warning");
    screen.keyPressed(KEY_SELECT);
    screen.keyPressed(KEY_A);
    screen.keyPressed(KEY_START);
    CHECK(screen.usbScreen != NULL);
    screen.keyPressed(KEY_B);
    screen.keyPressed(KEY_B);
    screen.keyPressed(KEY_START);
    CHECK(screen.usbScreen != NULL);
    screen.keyPressed(KEY_B);
    screen.keyPressed(KEY_START);
    CHECK(screen.usbScreen == NULL && !hasStorageInterface());

    // Ejected, then connected again
    openUsb(screen);
    mount();
    tud_msc_start_stop_cb(0, 0, false, true);
    CHECK(mount() == CARD_SECTORS);
    // The card is taken out
    card.type = CARD_NONE;
    CHECK(tud_msc_read10_cb(0, 0, 0, work, 512) < 0 && !tud_msc_test_unit_ready_cb(0) && mount() == 0);
    show(screen, "failed");
    screen.keyPressed(KEY_SELECT);
    CHECK(screen.usbScreen == NULL && screen.storageStatus == STORAGE_NO_CARD);

    // Without a card the USB connection stays as it is
    int before = reconnects;
    openUsb(screen);
    show(screen, "nocard");
    CHECK(!hasStorageInterface() && reconnects == before);
    screen.keyPressed(KEY_SELECT);
    CHECK(screen.usbScreen == NULL && reconnects == before && exits == 0);

    // The connection also ends with the screen
    card.type = CARD_LARGE;
    { SettingsScreen other(onReturn, NULL, 0, 1); openUsb(other); CHECK(hasStorageInterface()); }
    CHECK(!hasStorageInterface());
}

static void testSettings() {
    SettingsScreen screen(onReturn, NULL, 0, 1);
    screen.keyPressed(KEY_LEFT);
    screen.keyPressed(KEY_DOWN);
    screen.keyPressed(KEY_A);
    CHECK(settings.volume == Settings().volume - 1);
    screen.keyPressed(KEY_DOWN);
    CHECK(settings.music != Settings().music);
    screen.keyPressed(KEY_RIGHT); // Does nothing for the USB storage
    CHECK(screen.settings.music == settings.music && screen.usbScreen == NULL);
    screen.keyPressed(KEY_DOWN);
    screen.keyPressed(KEY_A);
    CHECK(resets == 0);
    screen.keyPressed(KEY_A);
    CHECK(resets == 1);
    screen.keyPressed(KEY_SELECT);
    CHECK(exits == 1);
}

// Usage: usb_test [folder for screenshots]
int main(int argc, char **argv) {
    folder = argc > 1 ? argv[1] : "";
    if(!freopen("/dev/null", "w", stdout))
        return 1;
    testSettingKeys();
    testStorage();
    testSettings();
    fprintf(stderr, "USB storage passed\n");
    return 0;
}
