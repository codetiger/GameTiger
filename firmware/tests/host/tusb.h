#pragma once

// The parts of TinyUSB that usbstorage.cpp uses

#include <stdint.h>

struct __attribute__((packed)) tusb_desc_device_t {
    uint8_t bLength, bDescriptorType;
    uint16_t bcdUSB;
    uint8_t bDeviceClass, bDeviceSubClass, bDeviceProtocol, bMaxPacketSize0;
    uint16_t idVendor, idProduct, bcdDevice;
    uint8_t iManufacturer, iProduct, iSerialNumber, bNumConfigurations;
};

struct __attribute__((packed)) tusb_desc_configuration_t {
    uint8_t bLength, bDescriptorType;
    uint16_t wTotalLength;
    uint8_t bNumInterfaces, bConfigurationValue, iConfiguration, bmAttributes, bMaxPower;
};

#define TUD_MSC_DESCRIPTOR(number, text, out, in, size) \
    9, 4, number, 0, 2, 8, 6, 0x50, text, \
    7, 5, out, 2, size & 0xff, size >> 8, 0, \
    7, 5, in, 2, size & 0xff, size >> 8, 0

enum { SCSI_SENSE_ILLEGAL_REQUEST = 5 };

bool tud_disconnect();
bool tud_connect();
bool tud_msc_set_sense(uint8_t lun, uint8_t key, uint8_t code, uint8_t qualifier);
