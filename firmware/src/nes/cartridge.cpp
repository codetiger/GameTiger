// The header of the files, and the chips of the cartridges, which switch between parts of
// the program and the pictures

#include <string.h>

#include "nes/nes_private.h"

static const uint8_t supported[] = {0, 1, 2, 3, 4, 7, 11, 28, 34, 66, 71, 206};

bool nesReadHeader(const uint8_t *header, NesInfo &info) {
    if(memcmp(header, "NES\x1a", 4) != 0 || header[4] == 0)
        return false;
    memset(&info, 0, sizeof(info));
    const bool isNew = (header[7] & 0x0c) == 0x08;
    // Old tools left texts in the unused part
    const bool isClean = isNew || (header[12] | header[13] | header[14] | header[15]) == 0;
    uint32_t prgUnits = header[4], chrUnits = header[5];
    info.mapper = header[6] >> 4 | (isClean ? header[7] & 0xf0 : 0);
    info.prgRamSize = 8192;
    if(isNew) {
        info.mapper |= (header[8] & 15) << 8;
        if((header[9] & 15) == 15 || header[9] >> 4 == 15) // Sizes that no real game has
            return false;
        prgUnits |= (header[9] & 15) << 8;
        chrUnits |= (header[9] >> 4) << 8;
        const uint32_t shift = (header[10] & 15) > header[10] >> 4 ? header[10] & 15 : header[10] >> 4;
        if(shift == 9) // 32 KB
            info.prgRamSize = 32768;
    }
    info.prgStart = NES_HEADER_SIZE + (header[6] & 4 ? 512 : 0);
    info.prgSize = prgUnits * 16384;
    info.chrStart = info.prgStart + info.prgSize;
    info.chrSize = chrUnits * 8192;
    info.chrRamSize = info.chrSize == 0 ? 8192 : 0;
    info.isVertical = header[6] & 1;
    info.hasBattery = header[6] & 2;
    info.hasFourScreens = header[6] & 8;
    return true;
}

bool nesIsSupported(const NesInfo &info) {
    return memchr(supported, info.mapper, sizeof(supported)) != NULL && info.mapper < 256;
}

// A slot has 8 KB. Banks from the end have negative numbers.
static void setPrg(Nes &nes, int slot, int bank) {
    const int count = nes.info.prgSize / 8192;
    bank = bank < 0 ? count + bank : bank % count;
    nes.map[4 + slot] = (uintptr_t)nes.prg + bank * 8192 - (4 + slot) * 8192;
}

static void setPrg16(Nes &nes, int slot, int bank) {
    setPrg(nes, slot * 2, bank * 2);
    setPrg(nes, slot * 2 + 1, bank * 2 + 1);
}

static void setPrg32(Nes &nes, int bank) {
    setPrg16(nes, 0, bank * 2);
    setPrg16(nes, 1, bank * 2 + 1);
}

// Slots and banks have 1 KB
static void setChr(Nes &nes, int slot, int count, int bank) {
    const int banks = (nes.chrRam != NULL ? nes.info.chrRamSize : nes.info.chrSize) / 1024;
    for (int i = 0; i < count; i++)
        nes.chr[slot + i] = (uintptr_t)nes.chrData + (bank + i) % banks * 1024 - (slot + i) * 1024;
}

static void setNames(Nes &nes, int a, int b, int c, int d) {
    if(nes.info.hasFourScreens)
        a = 0, b = 1, c = 2, d = 3;
    const int pages[] = {a, b, c, d};
    for (int i = 0; i < 4; i++)
        nes.names[i] = nes.nameRam + pages[i] * 1024;
}

static void setVertical(Nes &nes, bool isVertical) {
    if(isVertical)
        setNames(nes, 0, 1, 0, 1);
    else
        setNames(nes, 0, 0, 1, 1);
}

static void updateMmc1(Nes &nes) {
    const uint8_t mode = nes.control1;
    switch(mode & 3) {
        case 0: setNames(nes, 0, 0, 0, 0); break;
        case 1: setNames(nes, 1, 1, 1, 1); break;
        case 2: setVertical(nes, true); break;
        case 3: setVertical(nes, false); break;
    }
    // Cartridges without fixed pictures use some of these bits for larger programs and
    // more memory
    const uint8_t chr = nes.registers[0];
    const int outer = nes.info.prgSize > 256 * 1024 ? chr & 16 : 0;
    const int bank = (nes.registers[2] & 15) | outer;
    if(!(mode & 8))
        setPrg32(nes, bank >> 1);
    else if(mode & 4) {
        setPrg16(nes, 0, bank);
        setPrg16(nes, 1, outer | 15);
    } else {
        setPrg16(nes, 0, outer);
        setPrg16(nes, 1, bank);
    }
    if(mode & 16) {
        setChr(nes, 0, 4, chr * 4);
        setChr(nes, 4, 4, nes.registers[1] * 4);
    } else
        setChr(nes, 0, 8, (chr & 30) * 4);
    if(nes.info.prgRamSize > 8192)
        nes.map[3] = (uintptr_t)nes.prgRam + (chr >> 2 & 3) * 8192 - 0x6000;
}

static void writeMmc1(Nes &nes, uint32_t address, uint8_t value) {
    // It ignores the second one of two writes in a row
    const bool isIgnored = nes.lastWrite == nes.clock;
    nes.lastWrite = nes.clock;
    if(isIgnored)
        return;
    if(value & 0x80) {
        nes.shiftCount = nes.shift1 = 0;
        nes.control1 |= 0x0c;
        updateMmc1(nes);
        return;
    }
    nes.shift1 |= (value & 1) << nes.shiftCount;
    if(++nes.shiftCount < 5)
        return;
    if((address >> 13) == 4)
        nes.control1 = nes.shift1;
    else
        nes.registers[(address >> 13) - 5] = nes.shift1;
    nes.shiftCount = nes.shift1 = 0;
    updateMmc1(nes);
}

static void updateMmc3(Nes &nes) {
    const uint8_t *r = nes.registers;
    const int swap = nes.bankSelect & 0x80 ? 4 : 0;
    setChr(nes, swap, 2, r[0] & 0xfe);
    setChr(nes, swap + 2, 2, r[1] & 0xfe);
    for (int i = 0; i < 4; i++)
        setChr(nes, (4 ^ swap) + i, 1, r[2 + i]);
    const bool isSwapped = nes.bankSelect & 0x40;
    setPrg(nes, isSwapped ? 2 : 0, r[6] & 63);
    setPrg(nes, 1, r[7] & 63);
    setPrg(nes, isSwapped ? 0 : 2, -2);
    setPrg(nes, 3, -1);
}

static void writeMmc3(Nes &nes, uint32_t address, uint8_t value) {
    const bool isOdd = address & 1;
    switch(address >> 13) {
        case 4:
            if(isOdd)
                nes.registers[nes.bankSelect & 7] = value;
            else
                nes.bankSelect = nes.info.mapper == 206 ? value & 7 : value;
            updateMmc3(nes);
            break;
        case 5:
            if(!isOdd && nes.info.mapper == 4)
                setVertical(nes, !(value & 1));
            break;
        case 6:
            if(isOdd) {
                nes.irqCounter = 0;
                nes.irqReload = true;
            } else
                nes.irqLatch = value;
            break;
        case 7:
            nes.irqEnabled = isOdd;
            if(!isOdd)
                nes.irqs &= ~IRQ_CARTRIDGE;
            break;
    }
}

// The chip counts the lines by watching how the pictures of the tiles are read
void nesCountLine(Nes &nes) {
    if(nes.irqCounter == 0 || nes.irqReload)
        nes.irqCounter = nes.irqLatch;
    else
        nes.irqCounter--;
    nes.irqReload = false;
    if(nes.irqCounter == 0 && nes.irqEnabled)
        nes.irqs |= IRQ_CARTRIDGE;
}

// Made for collections of homebrew games
static void updateAction53(Nes &nes) {
    const uint8_t mode = nes.registers[2];
    const int page = nes.registers[4];
    switch(mode & 3) {
        case 0:
        case 1: setNames(nes, page, page, page, page); break;
        case 2: setVertical(nes, true); break;
        case 3: setVertical(nes, false); break;
    }
    setChr(nes, 0, 8, (nes.registers[0] & 3) * 8);
    // The size of the game says how many bits it can choose itself
    const int outer = nes.registers[3] << 1, inner = nes.registers[1];
    const int gameMask = (2 << (mode >> 4 & 3)) - 1;
    for (int i = 0; i < 2; i++) {
        int bank;
        if(!(mode & 8)) // 32 KB at once
            bank = (outer & ~gameMask) | ((inner << 1 | i) & gameMask);
        else if((mode >> 2 & 1) == i) // One half is always the same
            bank = outer | i;
        else
            bank = (outer & ~gameMask) | (inner & gameMask);
        setPrg16(nes, i, bank);
    }
}

static void writeAction53(Nes &nes, uint8_t value) {
    const int index = nes.bankSelect;
    nes.registers[index] = value;
    if(index == 2)
        nes.registers[4] = value & 1;
    else if(index < 2 && !(nes.registers[2] & 2))
        nes.registers[4] = value >> 4 & 1;
    updateAction53(nes);
}

void nesWriteCartridge(Nes &nes, uint32_t address, uint8_t value) {
    switch(nes.info.mapper) {
        case 1:
            writeMmc1(nes, address, value);
            break;
        case 2:
            setPrg16(nes, 0, value);
            break;
        case 3:
            setChr(nes, 0, 8, value * 8);
            break;
        case 4:
        case 206:
            writeMmc3(nes, address, value);
            break;
        case 7:
            setPrg32(nes, value & 15);
            if(value & 16)
                setNames(nes, 1, 1, 1, 1);
            else
                setNames(nes, 0, 0, 0, 0);
            break;
        case 11:
            setPrg32(nes, value & 15);
            setChr(nes, 0, 8, (value >> 4) * 8);
            break;
        case 28:
            writeAction53(nes, value);
            break;
        case 34:
            setPrg32(nes, value);
            break;
        case 66:
            setPrg32(nes, value >> 4 & 3);
            setChr(nes, 0, 8, (value & 3) * 8);
            break;
        case 71:
            if(address >= 0xc000)
                setPrg16(nes, 0, value);
            else if(address >= 0x9000 && address < 0xa000) { // Only one game
                const int page = value >> 4 & 1;
                setNames(nes, page, page, page, page);
            }
            break;
    }
}

// Between the hardware and the memory. Only one kind of cartridge has something there.
void nesWriteCartridgeSelect(Nes &nes, uint8_t value) {
    if(nes.info.mapper == 28)
        nes.bankSelect = (value >> 6 & 2) | (value & 1);
}

void nesStartCartridge(Nes &nes) {
    // Reading from the addresses of the hardware does not use these, but a broken game
    // may try to run code there
    for (int i = 1; i < 3; i++)
        nes.map[i] = (uintptr_t)nes.prg - i * 8192;
    nes.map[0] = (uintptr_t)nes.ram; // Games also run code from there
    nes.map[3] = (uintptr_t)nes.prgRam - 0x6000;
    nes.map[8] = (uintptr_t)nes.ram - 0x10000;
    setVertical(nes, nes.info.isVertical);
    setChr(nes, 0, 8, 0);
    setPrg16(nes, 0, 0);
    setPrg(nes, 2, -2);
    setPrg(nes, 3, -1);
    nes.lastWrite = -1;
    nes.hasLineCounter = nes.info.mapper == 4;
    switch(nes.info.mapper) {
        case 1:
            nes.control1 = 0x0c;
            updateMmc1(nes);
            break;
        case 4:
        case 206: {
            static const uint8_t banks[8] = {0, 2, 4, 5, 6, 7, 0, 1};
            memcpy(nes.registers, banks, sizeof(banks));
            updateMmc3(nes);
            break;
        }
        case 28:
            nes.registers[1] = 15; // The last part of the program is where it starts
            nes.registers[2] = 0x3a;
            nes.registers[3] = 0xff;
            updateAction53(nes);
            break;
        case 7:
            setNames(nes, 0, 0, 0, 0);
            [[fallthrough]];
        case 11:
        case 34:
        case 66:
            setPrg32(nes, 0);
            break;
    }
}
