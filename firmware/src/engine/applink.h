#ifndef _GAME_TIGER_APPLINK_H
#define _GAME_TIGER_APPLINK_H

// How the firmware and a separate program in the slot for games work together. Also
// included by these programs, which can be written in C.

#include <stdint.h>

// The slot, at ROM_AREA_OFFSET in saveflash.cpp. A program is linked to this address.
#define APP_ADDRESS 0x10200000u
// Programs can keep their saves here. Neither the firmware nor other games use this
// part of the flash.
#define APP_SAVE_START 0x101c0000u
#define APP_SAVE_END 0x10200000u

// The first 256 bytes of the slot. The vector table follows.
#define APP_HEADER_SIZE 256
#define APP_MAGIC 0x50414754u // "TGAP"
#define APP_VERSION 1 // Of this file. The firmware only starts programs with the same one.

typedef struct {
    uint32_t magic;
    uint32_t version;
    uint32_t address; // Always APP_ADDRESS
    uint32_t size; // Of the whole file, with this header
    uint32_t checksum; // CRC-32 of everything after this header
    char keys[236]; // What they do, shown before the start: "A\tShoot\nB\tOpen", with a zero at the end
} AppHeader;

// The firmware and the program start each other with a restart of the chip. A note in
// the scratch register 0 of the watchdog says why, and register 1 has a value for it.
// Register 2 says which file from the card the program should open: the CRC-32 of its
// path, such as "/x86/disks/Linux.img", or 0 if the player did not choose one.
// They do not survive a power cycle, which therefore always leads to the menu.
#define APP_NOTE_START 0x47545354u // Start the program in the slot. The value is the volume, 0 to 256.
#define APP_NOTE_RETURNED 0x47545245u // It has ended

#endif
