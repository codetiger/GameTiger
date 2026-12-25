// The processor, a 6502 without decimal numbers, and what it can reach

#include "nes/nes_private.h"

static void copySprites(Nes &nes, uint32_t page) {
    for (int i = 0; i < 256; i++)
        nes.oam[(nes.oamAddress + i) & 0xff] = nesRead(nes, page << 8 | i);
    nes.spritesChanged = true;
    nes.clock += 513;
}

static uint8_t readHardware(Nes &nes, uint32_t address) {
    if(address < 0x4000)
        return nesReadPicture(nes, address);
    if(address == 0x4015)
        return nesReadSound(nes);
    if(address == 0x4016) {
        if(nes.strobe)
            nes.shift = nes.buttons;
        const uint8_t value = nes.shift & 1;
        nes.shift = nes.shift >> 1 | 0x80;
        return 0x40 | value;
    }
    // Nothing answers, so the last byte is still there
    return address >> 8;
}

static void writeHardware(Nes &nes, uint32_t address, uint8_t value) {
    if(address < 0x4000)
        nesWritePicture(nes, address, value);
    else if(address == 0x4014)
        copySprites(nes, value);
    else if(address == 0x4016) {
        if(nes.strobe && !(value & 1))
            nes.shift = nes.buttons;
        nes.strobe = value & 1;
    } else if(address < 0x4018)
        nesWriteSound(nes, address, value);
    else if(address >= 0x5000)
        nesWriteCartridgeSelect(nes, value);
}

uint8_t NES_CODE nesRead(Nes &nes, uint32_t address) {
    if(address < 0x2000)
        return nes.ram[address & 0x7ff];
    if(address >= 0x6000)
        return *nesFind(nes.map[address >> 13], address);
    return readHardware(nes, address);
}

void NES_CODE nesWrite(Nes &nes, uint32_t address, uint32_t value) {
    if(address < 0x2000)
        nes.ram[address & 0x7ff] = value;
    else if(address >= 0x8000)
        nesWriteCartridge(nes, address, value);
    else if(address >= 0x6000) {
        uint8_t *data = (uint8_t*)nesFind(nes.map[3], address);
        if(*data != (uint8_t)value) {
            *data = value;
            nes.prgRamChanged = true;
        }
    } else
        writeHardware(nes, address, value);
}

static inline uint8_t packFlags(const Nes &nes, uint32_t nz, uint32_t carry) {
    return nes.flags | 0x20 | carry | (nes.overflow ? 0x40 : 0) | ((nz & 0xff) == 0 ? 2 : 0) | (nz & 0x180 ? 0x80 : 0);
}

static void NES_CODE interrupt(Nes &nes, uint32_t vector) {
    nes.ram[0x100 | nes.sp--] = nes.pc >> 8;
    nes.ram[0x100 | nes.sp--] = nes.pc;
    nes.ram[0x100 | nes.sp--] = packFlags(nes, nes.nz, nes.carry);
    nes.flags |= FLAG_IRQ_OFF;
    nes.pc = nesRead(nes, vector) | nesRead(nes, vector + 1) << 8;
    nes.clock += 7;
}

// Registers are in local variables, which the compiler keeps in real registers as far as
// possible. The hardware needs the time, and can change it and the deadline.
static void NES_CODE runProcessor(Nes &nes) {
    uint32_t pc = nes.pc & 0xffff, a = nes.a, x = nes.x, y = nes.y, nz = nes.nz, carry = nes.carry;
    int32_t clock = nes.clock;
    uint32_t address, value;

#define OP(code) op_##code
#define ROW(h) &&OP(h##0), &&OP(h##1), &&OP(h##2), &&OP(h##3), &&OP(h##4), &&OP(h##5), &&OP(h##6), &&OP(h##7), \
               &&OP(h##8), &&OP(h##9), &&OP(h##A), &&OP(h##B), &&OP(h##C), &&OP(h##D), &&OP(h##E), &&OP(h##F)
    static const void *const NES_DATA table[256] = {
        ROW(0), ROW(1), ROW(2), ROW(3), ROW(4), ROW(5), ROW(6), ROW(7), ROW(8), ROW(9), ROW(A), ROW(B), ROW(C), ROW(D), ROW(E), ROW(F)};

#define FETCH() (value = *nesFind(nes.map[pc >> 13], pc), pc++, value)
#ifdef NES_TRACE
#define TRACE() do { nes.pc = pc; nes.a = a; nes.x = x; nes.y = y; nes.nz = nz; nes.carry = carry; nes.clock = clock; NES_TRACE(nes, packFlags(nes, nz, carry)); } while(0)
#else
#define TRACE() do {} while(0)
#endif
#define NEXT(cycles) do { clock += cycles; goto next; } while(0)

// Addresses. The reading ones take one more cycle if they cross a page.
#define IMMEDIATE() (address = pc++)
#define ZERO() (address = FETCH())
#define ZERO_X() (address = (FETCH() + x) & 0xff)
#define ZERO_Y() (address = (FETCH() + y) & 0xff)
#define ABSOLUTE() do { address = FETCH(); address |= FETCH() << 8; } while(0)
#define INDEXED(index) do { ABSOLUTE(); address = (address + index) & 0xffff; } while(0)
#define INDEXED_READ(index) do { ABSOLUTE(); if((address & 0xff) + index > 0xff) clock++; address = (address + index) & 0xffff; } while(0)
#define INDIRECT_X() do { FETCH(); value = (value + x) & 0xff; address = nes.ram[value] | nes.ram[(value + 1) & 0xff] << 8; } while(0)
#define POINTER() do { FETCH(); address = nes.ram[value] | nes.ram[(value + 1) & 0xff] << 8; } while(0)
#define INDIRECT_Y() do { POINTER(); address = (address + y) & 0xffff; } while(0)
#define INDIRECT_Y_READ() do { POINTER(); if((address & 0xff) + y > 0xff) clock++; address = (address + y) & 0xffff; } while(0)

#define LOAD_CODE() (value = *nesFind(nes.map[address >> 13], address))
#define LOAD_ZERO() (value = nes.ram[address])
#define STORE_ZERO(v) (nes.ram[address] = (v))
#define LOAD() do { nes.clock = clock; value = nesRead(nes, address); } while(0)
#define STORE(v) do { nes.clock = clock; nesWrite(nes, address, v); clock = nes.clock; } while(0)
// Instructions that change a value write the old one first
#define STORE_AGAIN(v) do { nes.clock = clock; if(address >= 0x8000) nesWrite(nes, address, old); nesWrite(nes, address, v); clock = nes.clock; } while(0)

// Operations on value
#define DO_LDA() (nz = a = value)
#define DO_LDX() (nz = x = value)
#define DO_LDY() (nz = y = value)
#define DO_LAX() (nz = a = x = value)
#define DO_ORA() (nz = a |= value)
#define DO_AND() (nz = a &= value)
#define DO_EOR() (nz = a ^= value)
#define DO_ADC() do { const uint32_t sum = a + value + carry; nes.overflow = ~(a ^ value) & (a ^ sum) & 0x80; carry = sum >> 8; nz = a = sum & 0xff; } while(0)
#define DO_SBC() do { value ^= 0xff; DO_ADC(); } while(0)
#define DO_COMPARE(r) do { nz = (r) - value; carry = (r) >= value; nz &= 0xff; } while(0)
#define DO_CMP() DO_COMPARE(a)
#define DO_CPX() DO_COMPARE(x)
#define DO_CPY() DO_COMPARE(y)
#define DO_BIT() do { nes.overflow = value & 0x40; nz = (value & a) | (value & 0x80) << 1; } while(0)
#define DO_NOP() do {} while(0)
#define DO_ASL() do { carry = value >> 7; nz = value = value << 1 & 0xff; } while(0)
#define DO_LSR() do { carry = value & 1; nz = value = value >> 1; } while(0)
#define DO_ROL() do { value = value << 1 | carry; carry = value >> 8; nz = value &= 0xff; } while(0)
#define DO_ROR() do { value |= carry << 8; carry = value & 1; nz = value >>= 1; } while(0)
#define DO_INC() (nz = value = (value + 1) & 0xff)
#define DO_DEC() (nz = value = (value - 1) & 0xff)

// All ways to read an operand, and to change one in place
#define READ_IMMEDIATE(code, name) OP(code): IMMEDIATE(); LOAD_CODE(); DO_##name(); NEXT(2);
#define READ_ZERO(code, name) OP(code): ZERO(); LOAD_ZERO(); DO_##name(); NEXT(3);
#define READ_ZERO_INDEXED(code, name, R) OP(code): ZERO_##R(); LOAD_ZERO(); DO_##name(); NEXT(4);
#define READ_ABSOLUTE(code, name) OP(code): ABSOLUTE(); LOAD(); DO_##name(); NEXT(4);
#define READ_INDEXED(code, name, r) OP(code): INDEXED_READ(r); LOAD(); DO_##name(); NEXT(4);
#define READ_INDIRECT_X(code, name) OP(code): INDIRECT_X(); LOAD(); DO_##name(); NEXT(6);
#define READ_INDIRECT_Y(code, name) OP(code): INDIRECT_Y_READ(); LOAD(); DO_##name(); NEXT(5);
#define READ_ALL(name, imm, zero, zerox, abs, absx, absy, indx, indy) \
    READ_IMMEDIATE(imm, name) READ_ZERO(zero, name) READ_ZERO_INDEXED(zerox, name, X) READ_ABSOLUTE(abs, name) \
    READ_INDEXED(absx, name, x) READ_INDEXED(absy, name, y) READ_INDIRECT_X(indx, name) READ_INDIRECT_Y(indy, name)

#define CHANGE(name, cycles) { LOAD(); const uint32_t old = value; DO_##name(); STORE_AGAIN(value); } NEXT(cycles);
#define CHANGE_MEMORY(name, zero, zerox, abs, absx) \
    OP(zero): ZERO(); LOAD_ZERO(); DO_##name(); STORE_ZERO(value); NEXT(5); \
    OP(zerox): ZERO_X(); LOAD_ZERO(); DO_##name(); STORE_ZERO(value); NEXT(6); \
    OP(abs): ABSOLUTE(); CHANGE(name, 6) \
    OP(absx): INDEXED(x); CHANGE(name, 7)
#define PUSH(v) (nes.ram[0x100 | nes.sp] = (v), nes.sp--)
#define PULL() (nes.sp++, nes.ram[0x100 | nes.sp])
#define BRANCH(condition) \
    if(condition) { \
        FETCH(); \
        const uint32_t target = (pc + (int8_t)value) & 0xffff; \
        clock += ((pc ^ target) & 0xff00) ? 4 : 3; \
        pc = target; \
        goto next; \
    } \
    pc++; \
    NEXT(2);
// Interrupts are only looked at before this function starts, so leave it
#define CHECK_INTERRUPTS() do { if(nes.irqs != 0) nes.deadline = clock; } while(0)

next:
    if(clock >= nes.deadline)
        goto done;
    TRACE();
    goto *table[FETCH()];

    READ_ALL(ORA, 09, 05, 15, 0D, 1D, 19, 01, 11)
    READ_ALL(AND, 29, 25, 35, 2D, 3D, 39, 21, 31)
    READ_ALL(EOR, 49, 45, 55, 4D, 5D, 59, 41, 51)
    READ_ALL(ADC, 69, 65, 75, 6D, 7D, 79, 61, 71)
    READ_ALL(SBC, E9, E5, F5, ED, FD, F9, E1, F1)
    READ_ALL(CMP, C9, C5, D5, CD, DD, D9, C1, D1)
    READ_ALL(LDA, A9, A5, B5, AD, BD, B9, A1, B1)

    READ_IMMEDIATE(A2, LDX) READ_ZERO(A6, LDX) READ_ZERO_INDEXED(B6, LDX, Y) READ_ABSOLUTE(AE, LDX) READ_INDEXED(BE, LDX, y)
    READ_IMMEDIATE(A0, LDY) READ_ZERO(A4, LDY) READ_ZERO_INDEXED(B4, LDY, X) READ_ABSOLUTE(AC, LDY) READ_INDEXED(BC, LDY, x)
    READ_IMMEDIATE(E0, CPX) READ_ZERO(E4, CPX) READ_ABSOLUTE(EC, CPX)
    READ_IMMEDIATE(C0, CPY) READ_ZERO(C4, CPY) READ_ABSOLUTE(CC, CPY)
    READ_ZERO(24, BIT) READ_ABSOLUTE(2C, BIT)
    READ_ZERO(A7, LAX) READ_ZERO_INDEXED(B7, LAX, Y) READ_ABSOLUTE(AF, LAX) READ_INDEXED(BF, LAX, y) READ_INDIRECT_X(A3, LAX) READ_INDIRECT_Y(B3, LAX)

    CHANGE_MEMORY(ASL, 06, 16, 0E, 1E)
    CHANGE_MEMORY(ROL, 26, 36, 2E, 3E)
    CHANGE_MEMORY(LSR, 46, 56, 4E, 5E)
    CHANGE_MEMORY(ROR, 66, 76, 6E, 7E)
    CHANGE_MEMORY(DEC, C6, D6, CE, DE)
    CHANGE_MEMORY(INC, E6, F6, EE, FE)
    OP(0A): value = a; DO_ASL(); a = value; NEXT(2);
    OP(2A): value = a; DO_ROL(); a = value; NEXT(2);
    OP(4A): value = a; DO_LSR(); a = value; NEXT(2);
    OP(6A): value = a; DO_ROR(); a = value; NEXT(2);

    OP(85): ZERO(); STORE_ZERO(a); NEXT(3);
    OP(95): ZERO_X(); STORE_ZERO(a); NEXT(4);
    OP(8D): ABSOLUTE(); STORE(a); NEXT(4);
    OP(9D): INDEXED(x); STORE(a); NEXT(5);
    OP(99): INDEXED(y); STORE(a); NEXT(5);
    OP(81): INDIRECT_X(); STORE(a); NEXT(6);
    OP(91): INDIRECT_Y(); STORE(a); NEXT(6);
    OP(86): ZERO(); STORE_ZERO(x); NEXT(3);
    OP(96): ZERO_Y(); STORE_ZERO(x); NEXT(4);
    OP(8E): ABSOLUTE(); STORE(x); NEXT(4);
    OP(84): ZERO(); STORE_ZERO(y); NEXT(3);
    OP(94): ZERO_X(); STORE_ZERO(y); NEXT(4);
    OP(8C): ABSOLUTE(); STORE(y); NEXT(4);
    OP(87): ZERO(); STORE_ZERO(a & x); NEXT(3);
    OP(97): ZERO_Y(); STORE_ZERO(a & x); NEXT(4);
    OP(8F): ABSOLUTE(); STORE(a & x); NEXT(4);
    OP(83): INDIRECT_X(); STORE(a & x); NEXT(6);

    OP(AA): nz = x = a; NEXT(2);
    OP(A8): nz = y = a; NEXT(2);
    OP(8A): nz = a = x; NEXT(2);
    OP(98): nz = a = y; NEXT(2);
    OP(BA): nz = x = nes.sp; NEXT(2);
    OP(9A): nes.sp = x; NEXT(2);
    OP(E8): nz = x = (x + 1) & 0xff; NEXT(2);
    OP(C8): nz = y = (y + 1) & 0xff; NEXT(2);
    OP(CA): nz = x = (x - 1) & 0xff; NEXT(2);
    OP(88): nz = y = (y - 1) & 0xff; NEXT(2);

    OP(10): BRANCH(!(nz & 0x180))
    OP(30): BRANCH(nz & 0x180)
    OP(50): BRANCH(!nes.overflow)
    OP(70): BRANCH(nes.overflow)
    OP(90): BRANCH(!carry)
    OP(B0): BRANCH(carry)
    OP(D0): BRANCH(nz & 0xff)
    OP(F0): BRANCH(!(nz & 0xff))

    OP(4C): ABSOLUTE(); pc = address; NEXT(3);
    OP(6C): { // The address must not cross a page
        ABSOLUTE();
        LOAD();
        const uint32_t low = value;
        address = (address & 0xff00) | ((address + 1) & 0xff);
        LOAD();
        pc = low | value << 8;
        NEXT(5);
    }
    OP(20):
        ABSOLUTE();
        value = pc - 1;
        PUSH(value >> 8);
        PUSH(value);
        pc = address;
        NEXT(6);
    OP(60):
        pc = PULL();
        pc |= PULL() << 8;
        pc = (pc + 1) & 0xffff;
        NEXT(6);
    OP(40):
    OP(28):
        value = PULL();
        nes.flags = value & (FLAG_IRQ_OFF | FLAG_DECIMAL);
        nes.overflow = value & 0x40;
        carry = value & 1;
        nz = (value & 0x80) << 1 | (value & 2 ? 0 : 1);
        CHECK_INTERRUPTS();
        if(*nesFind(nes.map[(pc - 1) >> 13], pc - 1) == 0x28)
            NEXT(4);
        pc = PULL();
        pc |= PULL() << 8;
        NEXT(6);
    OP(00):
        pc = (pc + 1) & 0xffff;
        PUSH(pc >> 8);
        PUSH(pc);
        PUSH(packFlags(nes, nz, carry) | 0x10);
        nes.flags |= FLAG_IRQ_OFF;
        address = 0xfffe;
        LOAD_CODE();
        pc = value;
        address = 0xffff;
        LOAD_CODE();
        pc |= value << 8;
        NEXT(7);
    OP(48): PUSH(a); NEXT(3);
    OP(68): nz = a = PULL(); NEXT(4);
    OP(08): PUSH(packFlags(nes, nz, carry) | 0x10); NEXT(3);

    OP(18): carry = 0; NEXT(2);
    OP(38): carry = 1; NEXT(2);
    OP(58): nes.flags &= ~FLAG_IRQ_OFF; CHECK_INTERRUPTS(); NEXT(2);
    OP(78): nes.flags |= FLAG_IRQ_OFF; NEXT(2);
    OP(B8): nes.overflow = 0; NEXT(2);
    OP(D8): nes.flags &= ~FLAG_DECIMAL; NEXT(2);
    OP(F8): nes.flags |= FLAG_DECIMAL; NEXT(2);

    // Do nothing, or something rare
    OP(EA): OP(1A): OP(3A): OP(5A): OP(7A): OP(DA): OP(FA): NEXT(2);
    OP(80): OP(82): OP(89): OP(C2): OP(E2): pc++; NEXT(2);
    OP(04): OP(44): OP(64): pc++; NEXT(3);
    OP(14): OP(34): OP(54): OP(74): OP(D4): OP(F4): pc++; NEXT(4);
    READ_ABSOLUTE(0C, NOP)
    OP(1C): OP(3C): OP(5C): OP(7C): OP(DC): READ_INDEXED(FC, NOP, x)
    OP(EB): IMMEDIATE(); LOAD_CODE(); DO_SBC(); NEXT(2);
    OP(0B): OP(2B): IMMEDIATE(); LOAD_CODE(); DO_AND(); carry = a >> 7; NEXT(2);

    // Two operations at once. The makers did not document these, and few games use them.
    OP(03): OP(07): OP(0F): OP(13): OP(17): OP(1B): OP(1F): OP(23): OP(27): OP(2F): OP(33): OP(37): OP(3B): OP(3F):
    OP(43): OP(47): OP(4F): OP(53): OP(57): OP(5B): OP(5F): OP(63): OP(67): OP(6F): OP(73): OP(77): OP(7B): OP(7F):
    OP(C3): OP(C7): OP(CF): OP(D3): OP(D7): OP(DB): OP(DF): OP(E3): OP(E7): OP(EF): OP(F3): OP(F7): OP(FB): OP(FF):
    OP(4B): OP(6B): OP(CB): OP(AB): OP(8B): OP(9C): OP(9E): OP(9F): OP(93): OP(9B): OP(BB):
        nes.rareCode = value;
        goto done;

    // These stop the processor until a reset
    OP(02): OP(12): OP(22): OP(32): OP(42): OP(52): OP(62): OP(72): OP(92): OP(B2): OP(D2): OP(F2):
        pc--;
        nes.isJammed = true;
        clock = nes.deadline;

done:
    nes.pc = pc;
    nes.a = a;
    nes.x = x;
    nes.y = y;
    nes.nz = nz;
    nes.carry = carry;
    nes.clock = clock;
}

// Instructions that are rare, so they do not have to be fast. Works on the registers in
// the memory, after the code has been read. The first of two operations changes the
// memory, the second one combines the result with A.
static void runRare(Nes &nes, uint32_t code) {
    const uint32_t mode = code >> 2 & 7;
    auto fetch = [&nes]() { const uint8_t value = nesRead(nes, nes.pc); nes.pc = (nes.pc + 1) & 0xffff; return value; };
    auto setA = [&nes](uint32_t value) { nes.nz = nes.a = value; };
    auto add = [&nes, setA](uint32_t value) {
        const uint32_t sum = nes.a + value + nes.carry;
        nes.overflow = ~(nes.a ^ value) & (nes.a ^ sum) & 0x80;
        nes.carry = sum >> 8;
        setA(sum & 0xff);
    };

    if(mode == 2) {
        const uint32_t value = fetch();
        nes.clock += 2;
        switch(code) {
            case 0x4b:
                nes.carry = nes.a & value & 1;
                setA((nes.a & value) >> 1);
                break;
            case 0x6b:
                setA((nes.a & value) >> 1 | nes.carry << 7);
                nes.carry = nes.a >> 6 & 1;
                nes.overflow = (nes.a >> 6 ^ nes.a >> 5) & 1;
                break;
            case 0xcb: {
                const uint32_t both = nes.a & nes.x;
                nes.carry = both >= value;
                nes.nz = nes.x = both - value;
                break;
            }
            case 0xab:
                setA(value);
                nes.x = value;
                break;
            case 0x8b:
                setA(nes.x & value);
                break;
        }
        return;
    }

    static const uint8_t cycles[8] = {8, 5, 0, 6, 8, 6, 7, 7};
    uint32_t address = fetch(), index = 0;
    if(mode == 5)
        address = (address + nes.x) & 0xff;
    else if(mode == 0 || mode == 4) {
        if(mode == 0)
            address = (address + nes.x) & 0xff;
        address = nes.ram[address] | nes.ram[(address + 1) & 0xff] << 8;
        if(mode == 4)
            index = nes.y;
    } else if(mode != 1) {
        address |= fetch() << 8;
        const bool usesY = mode == 6 || code == 0x9e || code == 0x9f;
        if(mode != 3)
            index = usesY ? nes.y : nes.x;
    }
    const uint32_t start = address;
    address = (address + index) & 0xffff;

    if(code >> 5 == 4 || code >> 5 == 5) {
        if(code == 0xbb) {
            nes.nz = nes.a = nes.x = nes.sp &= nesRead(nes, address);
            nes.clock += 4;
            return;
        }
        if(code == 0x9b)
            nes.sp = nes.a & nes.x;
        const uint32_t value = (code == 0x9c ? nes.y : code == 0x9e ? nes.x : nes.a & nes.x) & ((start >> 8) + 1);
        if((start ^ address) & 0xff00) // The address is wrong after crossing a page
            address = value << 8 | (address & 0xff);
        nesWrite(nes, address, value);
        nes.clock += code == 0x93 ? 6 : 5;
        return;
    }

    const uint32_t old = nesRead(nes, address);
    uint32_t value = old;
    switch(code >> 5) {
        case 0: nes.carry = old >> 7; value = old << 1 & 0xff; setA(nes.a | value); break;
        case 1: value = (old << 1 | nes.carry) & 0xff; nes.carry = old >> 7; setA(nes.a & value); break;
        case 2: nes.carry = old & 1; value = old >> 1; setA(nes.a ^ value); break;
        case 3: value = old >> 1 | nes.carry << 7; nes.carry = old & 1; add(value); break;
        case 6: value = (old - 1) & 0xff; nes.carry = nes.a >= value; nes.nz = (nes.a - value) & 0xff; break;
        case 7: value = (old + 1) & 0xff; add(value ^ 0xff); break;
    }
    if(address >= 0x8000)
        nesWrite(nes, address, old);
    nesWrite(nes, address, value);
    nes.clock += cycles[mode];
}

void NES_CODE nesRunUntil(Nes &nes, int32_t clock) {
    while(nes.clock < clock) {
        if(nes.isJammed) {
            nes.clock = clock;
            return;
        }
        if(nes.nmi) {
            nes.nmi = false;
            interrupt(nes, 0xfffa);
        } else if(nes.irqs != 0 && !(nes.flags & FLAG_IRQ_OFF))
            interrupt(nes, 0xfffe);
        nes.deadline = clock;
        runProcessor(nes);
        if(nes.rareCode != 0) {
            const uint32_t code = nes.rareCode;
            nes.rareCode = 0;
            runRare(nes, code);
        }
    }
}
