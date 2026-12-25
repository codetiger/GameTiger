#ifndef _GAME_TIGER_NES_H
#define _GAME_TIGER_NES_H

#include <stddef.h>
#include <stdint.h>

// Emulates a NES of the NTSC type. It draws one line after the other, with the state at
// the start of each line, and does not know anything about the console.

#define NES_WIDTH 256
#define NES_HEIGHT 240
#define NES_HEADER_SIZE 16
#define NES_SOUND_CHUNK 64

enum NesButton : uint8_t { NES_A = 1, NES_B = 2, NES_SELECT = 4, NES_START = 8, NES_UP = 16, NES_DOWN = 32, NES_LEFT = 64, NES_RIGHT = 128 };

// What the header of a file says
struct NesInfo {
    uint32_t prgStart, prgSize; // Program, bytes in the file
    uint32_t chrStart, chrSize; // Pictures. The size is 0 if the cartridge has memory instead.
    uint32_t prgRamSize, chrRamSize;
    uint16_t mapper; // Type of the cartridge
    bool isVertical, hasFourScreens, hasBattery;
    uint32_t getFileSize() const { return this->chrStart + this->chrSize; }
};

// Returns false if this is not a NES game. The header has NES_HEADER_SIZE bytes.
bool nesReadHeader(const uint8_t *header, NesInfo &info);
bool nesIsSupported(const NesInfo &info);

struct NesPulse {
    uint8_t duty, volume, length, sweep, envelope, divider, sweepDivider, position;
    bool isConstant, isHalted, isStarted, sweepReload;
    uint16_t timer;
    int32_t left; // Until the next step, in parts of a cycle
};

struct NesTriangle {
    uint8_t length, linear, linearReload, position;
    bool isHalted, isStarted;
    uint16_t timer;
    int32_t left;
};

struct NesNoise {
    uint8_t volume, length, envelope, divider, rate;
    bool isConstant, isHalted, isStarted, isShort;
    uint16_t shift;
    int32_t left;
};

struct NesSamples { // Also called DMC
    uint8_t rate, level, bits, bitsLeft;
    bool hasIrq, isLooping, isSilent;
    uint16_t startAddress, startLength, address, length;
    int32_t left;
};

struct Nes {
    // Processor. Each entry is for 8 KB. It is the address of its data, less the one that
    // the game uses. So their sum is where to look.
    uintptr_t map[9];
    uint32_t pc;
    uint32_t nz; // Zero if the lowest 8 bits are 0, negative if bit 7 or 8 is set
    uint8_t a, x, y, sp;
    uint8_t carry, overflow, flags; // The last one has the other flags
    uint8_t rareCode; // An instruction that still has to be done, or 0
    bool isJammed;
    int32_t clock, deadline; // Cycles since the start of the frame
    uint8_t irqs; // One bit for each source
    bool nmi;

    // Picture
    uint8_t control, mask, status, oamAddress, readBuffer, fineX;
    bool isSecondWrite;
    uint8_t openBus;
    uint16_t v, t;
    uintptr_t chr[8]; // For 1 KB each, like map
    uint8_t *names[4];
    uint16_t colors[32];
    uint8_t palette[32];
    int32_t hitColumn; // Of sprite 0 in this line, or -1
    int32_t frameDots; // Part of a cycle left over from the last frame
    bool isOddFrame, spritesChanged;

    // Controller
    uint8_t buttons, shift;
    bool strobe;

    // Cartridge
    NesInfo info;
    const uint8_t *prg;
    const uint8_t *chrData;
    uint8_t *prgRam, *chrRam; // The second one is NULL if the pictures cannot change
    bool prgRamChanged;
    uint8_t registers[8], bankSelect, control1, shift1, shiftCount;
    int32_t lastWrite;
    uint8_t irqLatch, irqCounter;
    bool irqReload, irqEnabled, hasLineCounter;

    // Sound
    NesPulse pulses[2];
    NesTriangle triangle;
    NesNoise noise;
    NesSamples samples;
    uint8_t soundEnabled, frameStep, frameMode;
    int32_t soundTime; // Up to where the sound is finished, in parts of a cycle
    int32_t nextStep; // Next step of the frame counter, in the same parts
    int32_t soundCheck; // Next time that the sound may cause an interrupt
    int32_t soundLevel; // Slow average, to remove it

    // Set these before nesStart. The lines have NES_WIDTH pixels.
    void *user;
    uint16_t *(*getLine)(void *user, int line);
    void (*playSound)(void *user, const int16_t *samples, int count);
    int32_t soundStep; // Cycles for each sample, times NES_CYCLE

    // Large parts are at the end, as the processor reaches the first ones faster. The
    // memory of the console has to be followed by at least 6 KB, as a broken game can
    // run code behind it.
    uint8_t ram[2048];
    uint8_t nameRam[4096];
    uint8_t lineSprites[NES_HEIGHT][8];
    uint8_t spriteCount[NES_HEIGHT];
    uint8_t oam[256];
    int32_t sums[NES_SOUND_CHUNK];
};
static_assert(sizeof(Nes) - offsetof(Nes, ram) >= 8192 + 8);

#define NES_CYCLE 256
#define NES_CPU_HZ 1789773
#define NES_FRAME_CYCLES 29780.5f

// The memory has info.prgRamSize and info.chrRamSize bytes. It must start with zeros,
// or with the save of a game.
void nesStart(Nes &nes, const uint8_t *file, const NesInfo &info, uint8_t *prgRam, uint8_t *chrRam);
void nesReset(Nes &nes);
void nesRunFrame(Nes &nes);

#endif
