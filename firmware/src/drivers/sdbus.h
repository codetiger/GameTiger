#ifndef _GAME_TIGER_SDBUS_H
#define _GAME_TIGER_SDBUS_H

#include <stddef.h>
#include <stdint.h>

// The wires to the microSD card. Tests replace this with a simulated card.

// Sets up the pins, at the low speed that cards need at the start
void sdBusInit();
enum SdBusSpeed : uint8_t {
    SD_BUS_SAFE, // After errors
    SD_BUS_NORMAL, // The most that all cards allow
    SD_BUS_HIGH // Only after the card was switched to its high speed mode
};
void sdBusSetSpeed(SdBusSpeed speed);
void sdBusSelect(bool selected);
// Sends and receives at the same time. Sends 0xff if out is NULL, and drops what
// it receives if in is NULL.
void sdBusTransfer(const uint8_t *out, uint8_t *in, size_t size);
// The same for the data of a block. They return its CRC16.
uint16_t sdBusSendBlock(const uint8_t *out, size_t size);
uint16_t sdBusReceiveBlock(uint8_t *in, size_t size);

// Receives in the background, as far ahead as a buffer allows. The other transfers
// must not be used until it is closed, which drops what is left in the buffer.
void sdBusAllocateStream();
void sdBusFreeStream();
void sdBusOpenStream();
void sdBusCloseStream();
uint8_t sdBusStreamByte();
uint16_t sdBusStreamBlock(uint8_t *in, size_t size);

uint32_t sdBusTimeMS();

#endif
