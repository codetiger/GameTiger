#pragma once

#include "nes/nes.h"

#include "engine/overlay.h"

// Everything that runs all the time shares its memory with the Game Boy emulator
#define NES_CODE OVERLAY_CODE("nes")
#define NES_DATA OVERLAY_DATA("nes")

enum NesIrq : uint8_t { IRQ_CARTRIDGE = 1, IRQ_FRAME = 2, IRQ_SAMPLES = 4 };

// Flags of the processor that are not on their own
#define FLAG_IRQ_OFF 0x04
#define FLAG_DECIMAL 0x08

// For the map and the pictures
static inline const uint8_t *nesFind(uintptr_t base, uint32_t address) {
    return (const uint8_t*)(base + address);
}

// cpu.cpp
uint8_t nesRead(Nes &nes, uint32_t address);
void nesWrite(Nes &nes, uint32_t address, uint32_t value);
void nesRunUntil(Nes &nes, int32_t clock);

// ppu.cpp
uint8_t nesReadPicture(Nes &nes, uint32_t address);
void nesWritePicture(Nes &nes, uint32_t address, uint8_t value);
void nesDrawLine(Nes &nes, int line);

// apu.cpp
void nesRunSound(Nes &nes, int32_t clock);
uint8_t nesReadSound(Nes &nes);
void nesWriteSound(Nes &nes, uint32_t address, uint8_t value);
void nesStartSound(Nes &nes);
void nesFinishSoundFrame(Nes &nes, int32_t cycles);

// cartridge.cpp
void nesStartCartridge(Nes &nes);
void nesWriteCartridge(Nes &nes, uint32_t address, uint8_t value);
void nesWriteCartridgeSelect(Nes &nes, uint8_t value);
void nesCountLine(Nes &nes);
