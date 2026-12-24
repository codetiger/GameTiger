#include "drivers/usbstorage.h"

#include <string.h>

#include "drivers/sdcard.h"
#include "pico/time.h"
#include "tusb.h"

// The SDK sets up USB for the log and for flashing. While the storage is active,
// this adds one interface to what the SDK tells the computer. The linker sends the
// calls for these descriptors here, see CMakeLists.txt.

#define ENDPOINT_OUT 0x03
#define ENDPOINT_IN 0x83
#define ENDPOINT_SIZE 64
#define MAX_CONFIGURATION_SIZE 160

// How long to stay off, so that the computer notices it
#define RECONNECT_MS 150

#define SCSI_SYNCHRONIZE_CACHE 0x35

// Changed by the callbacks, which run in an interrupt. They must not print, as
// the log uses USB too.
static volatile bool active = false;
static volatile UsbStorageState state;

static void reconnect(bool withStorage) {
    tud_disconnect();
    active = withStorage;
    sleep_ms(RECONNECT_MS);
    tud_connect();
}

bool startUsbStorage() {
    if(!sdInit())
        return false;
    sdStartReadAhead();
    state = USB_STORAGE_WAITING;
    reconnect(true);
    return true;
}

void stopUsbStorage() {
    if(!active)
        return;
    reconnect(false);
    sdStopReadAhead();
}

UsbStorageState getUsbStorageState() {
    return state;
}

static bool isReady() {
    return active && (state == USB_STORAGE_WAITING || state == USB_STORAGE_IN_USE);
}

extern "C" {

const uint8_t *__real_tud_descriptor_device_cb();
const uint8_t *__real_tud_descriptor_configuration_cb(uint8_t index);

const uint8_t *__wrap_tud_descriptor_device_cb() {
    if(!active)
        return __real_tud_descriptor_device_cb();
    // Windows remembers the interfaces of each version of a device
    static tusb_desc_device_t descriptor;
    memcpy(&descriptor, __real_tud_descriptor_device_cb(), sizeof(descriptor));
    descriptor.bcdDevice++;
    return (const uint8_t*)&descriptor;
}

const uint8_t *__wrap_tud_descriptor_configuration_cb(uint8_t index) {
    const uint8_t *original = __real_tud_descriptor_configuration_cb(index);
    tusb_desc_configuration_t header;
    memcpy(&header, original, sizeof(header));
    static uint8_t descriptor[MAX_CONFIGURATION_SIZE];
    const uint8_t storage[] = {TUD_MSC_DESCRIPTOR(header.bNumInterfaces, 0, ENDPOINT_OUT, ENDPOINT_IN, ENDPOINT_SIZE)};
    if(!active || header.wTotalLength + sizeof(storage) > sizeof(descriptor))
        return original;

    memcpy(descriptor, original, header.wTotalLength);
    memcpy(descriptor + header.wTotalLength, storage, sizeof(storage));
    header.wTotalLength += sizeof(storage);
    header.bNumInterfaces++;
    memcpy(descriptor, &header, sizeof(header));
    return descriptor;
}

void tud_mount_cb() {
    // Connected again after it was ejected
    if(state == USB_STORAGE_EJECTED)
        state = USB_STORAGE_WAITING;
}

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor[8], uint8_t product[16], uint8_t revision[4]) {
    memcpy(vendor, "GameTigr", 8);
    memcpy(product, "SD card         ", 16);
    memcpy(revision, "1.0 ", 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) {
    return isReady();
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t *count, uint16_t *size) {
    *count = isReady() ? sdGetSectorCount() : 0;
    *size = SD_SECTOR_SIZE;
    if(*count > 0)
        state = USB_STORAGE_IN_USE;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power, bool start, bool loadEject) {
    if(loadEject && active && state != USB_STORAGE_FAILED)
        state = start ? USB_STORAGE_IN_USE : USB_STORAGE_EJECTED;
    return true;
}

static int32_t finish(bool ok, uint32_t size) {
    if(!ok) {
        state = USB_STORAGE_FAILED;
        return -1;
    }
    return size;
}

static bool isValid(uint32_t sector, uint32_t offset, uint32_t size) {
    uint32_t count = size / SD_SECTOR_SIZE, cardSize = sdGetSectorCount();
    return isReady() && offset == 0 && size % SD_SECTOR_SIZE == 0 && sector < cardSize && count <= cardSize - sector;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t sector, uint32_t offset, void *buffer, uint32_t size) {
    if(!isValid(sector, offset, size))
        return -1;
    return finish(sdReadAhead(sector, (uint8_t*)buffer, size / SD_SECTOR_SIZE), size);
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t sector, uint32_t offset, uint8_t *buffer, uint32_t size) {
    if(!isValid(sector, offset, size))
        return -1;
    return finish(sdWrite(sector, buffer, size / SD_SECTOR_SIZE), size);
}

int32_t tud_msc_scsi_cb(uint8_t lun, const uint8_t command[16], void *buffer, uint16_t size) {
    if(command[0] == SCSI_SYNCHRONIZE_CACHE) // Writes only return once they are done
        return 0;
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00); // Unknown command
    return -1;
}

}
