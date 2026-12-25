// Runs the parts of the console together

#include "nes/nes.h"

#include "nes/nes_private.h"

#define DOTS_PER_LINE 341
#define LINES_PER_FRAME 262
#define FIRST_LINE 21 // Of the picture. A frame starts with the lines after it.
#define SHOWS_PICTURE (nes.mask & 0x18)

void nesStart(Nes &nes, const uint8_t *file, const NesInfo &info, uint8_t *prgRam, uint8_t *chrRam) {
    void *user = nes.user;
    auto getLine = nes.getLine;
    auto playSound = nes.playSound;
    const int32_t soundStep = nes.soundStep;
    nes = Nes();
    nes.user = user;
    nes.getLine = getLine;
    nes.playSound = playSound;
    nes.soundStep = soundStep;
    nes.info = info;
    nes.prg = file + info.prgStart;
    nes.chrData = info.chrSize > 0 ? file + info.chrStart : chrRam;
    nes.chrRam = info.chrSize > 0 ? NULL : chrRam;
    nes.prgRam = prgRam;
    nes.spritesChanged = true;
    nesStartCartridge(nes);
    nesStartSound(nes);
    nesWritePicture(nes, 0x2001, 0xe1); // Changes the colors twice, to set all of them
    nesWritePicture(nes, 0x2001, 0);
    nes.nz = 1;
    nesReset(nes);
}

void nesReset(Nes &nes) {
    nes.sp -= 3;
    nes.flags |= FLAG_IRQ_OFF;
    nes.isJammed = nes.nmi = false;
    nes.pc = nesRead(nes, 0xfffc) | nesRead(nes, 0xfffd) << 8;
}

// Runs the processor up to a dot of a line
static inline void runTo(Nes &nes, int line, int dot) {
    nesRunUntil(nes, (nes.frameDots + line * DOTS_PER_LINE + dot) / 3);
}

static inline void copyColumn(Nes &nes) {
    nes.v = (nes.v & ~0x041f) | (nes.t & 0x041f);
}

static inline void nextRow(Nes &nes) {
    uint32_t v = nes.v;
    if((v & 0x7000) != 0x7000)
        v += 0x1000;
    else {
        v &= ~0x7000;
        const uint32_t row = v >> 5 & 31;
        if(row == 29)
            v = (v & ~0x03e0) ^ 0x0800;
        else if(row == 31)
            v &= ~0x03e0;
        else
            v += 0x20;
    }
    nes.v = v;
}

static void NES_CODE runPicture(Nes &nes) {
    const bool hasLineCounter = nes.hasLineCounter;
    for (int i = 0; i < NES_HEIGHT; i++) {
        const int line = FIRST_LINE + i;
        nesDrawLine(nes, i);
        if(nes.hitColumn >= 0) {
            runTo(nes, line, nes.hitColumn + 2);
            nes.status |= 0x40;
        }
        runTo(nes, line, 257);
        if(SHOWS_PICTURE) {
            nextRow(nes);
            copyColumn(nes);
            if(hasLineCounter) {
                runTo(nes, line, 260);
                nesCountLine(nes);
            }
        }
        runTo(nes, line, DOTS_PER_LINE);
        if(nes.clock * NES_CYCLE >= nes.soundCheck)
            nesRunSound(nes, nes.clock);
    }
}

void nesRunFrame(Nes &nes) {
    // The picture has just ended
    nes.status |= 0x80;
    if(nes.control & 0x80)
        nes.nmi = true;
    for (int line = 0; line < FIRST_LINE - 1; line++) {
        runTo(nes, line, DOTS_PER_LINE);
        if(nes.clock * NES_CYCLE >= nes.soundCheck)
            nesRunSound(nes, nes.clock);
    }

    // The line before the picture
    nes.status &= 0x1f;
    const int line = FIRST_LINE - 1;
    runTo(nes, line, 260);
    if(SHOWS_PICTURE) {
        copyColumn(nes);
        if(nes.hasLineCounter)
            nesCountLine(nes);
    }
    runTo(nes, line, 304);
    int dots = nes.frameDots + LINES_PER_FRAME * DOTS_PER_LINE;
    if(SHOWS_PICTURE) {
        nes.v = (nes.v & ~0x7be0) | (nes.t & 0x7be0);
        // Every second frame is one dot shorter
        if(nes.isOddFrame) {
            nes.frameDots--;
            dots--;
        }
    }
    nes.isOddFrame = !nes.isOddFrame;
    runTo(nes, line, DOTS_PER_LINE);

    runPicture(nes);
    runTo(nes, FIRST_LINE + NES_HEIGHT, DOTS_PER_LINE);

    // The next frame starts at 0 again
    const int32_t cycles = dots / 3;
    nesFinishSoundFrame(nes, cycles);
    nes.clock -= cycles;
    nes.lastWrite = -1;
    nes.frameDots = dots - cycles * 3;
}
