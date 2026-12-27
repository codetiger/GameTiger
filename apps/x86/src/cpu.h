#pragma once
#include <setjmp.h>
#include <initializer_list>
#include <stdint.h>
#include "ram.h"

namespace x86 {
// What the CPU is connected to
class Bus {
public:
    virtual ~Bus() = default;
    virtual uint8_t in(uint16_t port) = 0;
    virtual void out(uint16_t port, uint8_t value) = 0;
    virtual uint16_t in16(uint16_t port) { const uint8_t low = in(port); return low | in(port + 1) << 8; }
    virtual void out16(uint16_t port, uint16_t value) { out(port, value); out(port + 1, value >> 8); }
    // Returns the number of the interrupt that waits
    virtual uint8_t acknowledge() = 0;
    // Where a page of the graphics card is, or NULL if it needs the two functions below
    virtual uint8_t *map(uint32_t, bool) { return nullptr; }
    // For addresses without memory
    virtual uint32_t load(uint32_t, uint32_t) { return ~0u; }
    virtual void save(uint32_t, uint32_t, uint32_t) {}
    // The BIOS is not x86 code: its interrupts call this
    virtual void bios(uint8_t number) = 0;
};

enum Register : uint8_t { AX, CX, DX, BX, SP, BP, SI, DI };
enum Segment : uint8_t { ES, CS, SS, DS, FS, GS };
constexpr uint32_t
    CF = 1, PF = 4, AF = 0x10, ZF = 0x40, SF = 0x80, TF = 0x100, IF = 0x200, DF = 0x400, OF = 0x800,
    IOPL = 0x3000, NT = 0x4000, RF = 0x10000, VM = 0x20000;
enum Exception : uint8_t {
    DIVIDE_ERROR = 0, DEBUG_TRAP = 1, BREAKPOINT = 3, OVERFLOW_TRAP = 4, BOUND_ERROR = 5, INVALID_OPCODE = 6, NO_COPROCESSOR = 7,
    DOUBLE_FAULT = 8, INVALID_TSS = 10, NOT_PRESENT = 11, STACK_FAULT = 12, PROTECTION_FAULT = 13, PAGE_FAULT = 14
};
constexpr uint16_t kBiosSegment = 0xf000;

// An 80386 without a coprocessor: real, protected and virtual 8086 mode, paging and tasks.
// The busy part is in cpu.cpp, and what mostly operating systems need in system.cpp.
class Cpu {
public:
    // What the CPU remembers about a segment. The access has the bits 8 to 23 of the
    // upper half of a descriptor, without those of the limit.
    struct Descriptor { uint32_t base, limit; uint16_t selector, access; };
    struct Table { uint32_t base, limit; };
    struct State {
        uint32_t registers[8];
        Descriptor segments[6], ldt, task;
        Table gdt, idt;
        uint32_t ip, flags, cr0, cr2, cr3, debug[8];
        uint8_t halted, level, a20;
    };

    Cpu(RamPager &ram, Bus &bus);
    void reset();
    // Runs about this many instructions, or fewer if it waits for an interrupt
    void run(int count);
    bool halted() const { return halted_; }
    // After an exception that the guest could not handle. A PC restarts then.
    bool isShutDown() const { return shutDown_; }
    // Whether an interrupt waits
    void setInterrupt(bool waits) { interrupt_ = waits; updateAttention(); }
    void setA20(bool isOn);
    void forgetWindows(); // After the graphics card has changed its memory
    bool a20() const { return a20_ != ~0x100000u; }

    uint16_t get(Register r) const { return r_[r]; }
    void set(Register r, uint16_t value) { r_[r] = (r_[r] & 0xffff0000u) | value; }
    uint32_t get32(Register r) const { return r_[r]; }
    void set32(Register r, uint32_t value) { r_[r] = value; }
    uint16_t get(Segment s) const { return segments_[s].selector; }
    // Only for real mode
    void set(Segment s, uint16_t value) { setRealSegment(s, value); }
    void jump(uint16_t cs, uint16_t ip) { set(CS, cs); setIp(ip); halted_ = false; }
    uint32_t ip() const { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(next_)) + ipOffset_; }
    void repeatBios() { setIp(ip() - 3); } // Calls the BIOS again, after interrupts had a chance
    void waitForInterrupt() { control_ |= IF; halted_ = true; updateAttention(); }
    uint32_t flags() const;
    void setFlags(uint32_t value);
    State state() const;
    void setState(const State &state);

    // With the address that a segment has, for the BIOS
    uint8_t peek(Segment segment, uint32_t offset) { return systemLoad8(segments_[segment].base + offset); }
    void poke(Segment segment, uint32_t offset, uint8_t value) { systemSave8(segments_[segment].base + offset, value); }

    uint32_t executed = 0; // For measuring
private:
    // The part of the memory in which an address is, if that is known. There is one list for
    // programs and one for the system, as they have different rights.
    struct Window { uint32_t readable, writable; uint8_t *data; };
    static constexpr uint32_t kWindows = 64, kTranslations = 128, kNone = 0x200; // Neither the start of a page nor close to it
    struct Translation { uint32_t linear, physical; }; // With the flags of the page in the lower bits
    union Prefixes {
        uint32_t all;
        struct { uint8_t wide, wideAddress, repeat, segment; }; // The segment is one higher, or 0
    };

    // These are used the most, as the RP2040 reaches the first ones faster
    uint32_t r_[8]{};
    const uint8_t *next_ = nullptr, *codeEnd_ = nullptr; // The next byte of the program
    uint32_t zero_ = 1; // The flag is set if this is 0
    uint32_t sign_ = 0; // Has the sign in the highest bit, and the flag for parity is that of the lowest byte
    uint32_t carry_ = 0; // The highest bit is the carry, and an overflow if the next one is different
    uint32_t half_ = 0; // Bit 3
    uint32_t offset_ = 0; // Of the operand in the memory
    Prefixes prefix_{}, defaultPrefix_{};
    uint32_t control_ = 0; // The other flags
    uint32_t start_ = 0; // Of this instruction
    Window *windows_ = nullptr; // For the current level
    uint32_t ipOffset_ = 0; // From next_
    uint8_t *modified_ = nullptr; // Where writeBack stores the result
    int budget_ = 0;
    int stepBudget_ = -1; // What is left after a single step, or -1
    uint8_t modrm_ = 0, segment_ = 0; // Of the operand
    uint8_t attention_ = 0, level_ = 0;
    bool stackWide_ = false;
    const uint8_t *code_ = nullptr;
    uint32_t codeIp_ = 0, codeSize_ = 0;
    // Up to where the segments can be used without another check
    struct Limits { uint32_t base, readEnd, writeEnd; } limits_[6]{};

    RamPager &ram_;
    Bus &bus_;
    Descriptor segments_[6]{}, ldt_{}, task_{};
    Table gdt_{}, idt_{};
    uint32_t cr0_ = 0, cr2_ = 0, cr3_ = 0, debug_[8]{};
    uint32_t a20_ = ~0u; // Mask for addresses
    bool shadow_ = false, interrupt_ = false, halted_ = false, shutDown_ = false;
    // What an exception restores, as an instruction may only happen as a whole
    enum class Kept : uint8_t { Nothing, Stack, All } kept_ = Kept::Nothing;
    uint32_t keptStack_ = 0, keptControl_ = 0;
    Descriptor keptSegments_[2]{}; // CS and SS
    uint8_t keptLevel_ = 0;
    bool isExternal_ = false; // For the code of an error: not caused by the program
    int16_t delivering_ = -1; // The exception that is starting
    uint8_t fault_ = 0;
    uint32_t error_ = 0;
    uint32_t missing_ = 0;
    jmp_buf jump_;
    Window allWindows_[2][kWindows];
    Translation translations_[kTranslations];

    static constexpr uint32_t PE = 1, EM = 4, TS = 8, PG = 0x80000000u;
    bool isProtected() const { return cr0_ & PE && !(control_ & VM); }
    bool isVirtual() const { return control_ & VM; }
    void updateAttention() { attention_ = interrupt_ || shadow_ || halted_ || control_ & TF; }
    void endStep() {
        if (stepBudget_ < 0) return;
        budget_ = stepBudget_;
        stepBudget_ = -1;
        updateAttention();
    }
    void startShadow() { shadow_ = true; attention_ = 1; }

    // ---- Faults. These go back to the start of the instruction. ----
    [[noreturn]] void fault(uint8_t number, uint32_t error = 0);
    [[noreturn]] void invalid() { fault(INVALID_OPCODE); }
    void handleFault();
    void keepStack() { kept_ = Kept::Stack; keptStack_ = r_[SP]; }
    void keepAll();
    void release() { kept_ = Kept::Nothing; }

    // ---- Memory ----
    void forgetTranslations();
    void closeCode();
    uint32_t translate(uint32_t linear, bool isWrite, bool isUser);
    // Returns NULL if there is no memory, or only a ROM to write to. It is at the address missing_ then.
    uint8_t *open(uint32_t linear, bool isWrite, bool isUser);
    void checkLimit(uint8_t segment, uint32_t offset, uint32_t size, bool isWrite);
    uint32_t loadSlowly(uint32_t linear, uint32_t size, bool isUser);
    void saveSlowly(uint32_t linear, uint32_t size, uint32_t value, bool isUser);
    template <class T> T load(uint8_t segment, uint32_t offset);
    template <class T> void save(uint8_t segment, uint32_t offset, T value);
    // Reads something that is changed next. After that, writing it cannot fail.
    template <class T> T loadToModify(uint8_t segment, uint32_t offset);
    uint8_t systemLoad8(uint32_t linear) { return loadSlowly(linear, 1, false); }
    uint16_t systemLoad16(uint32_t linear) { return loadSlowly(linear, 2, false); }
    uint32_t systemLoad32(uint32_t linear) { return loadSlowly(linear, 4, false); }
    void systemSave8(uint32_t linear, uint8_t value) { saveSlowly(linear, 1, value, false); }
    void systemSave16(uint32_t linear, uint16_t value) { saveSlowly(linear, 2, value, false); }
    void systemSave32(uint32_t linear, uint32_t value) { saveSlowly(linear, 4, value, false); }

    // ---- Code ----
    void openCode();
    uint8_t fetchSlowly();
    uint8_t fetch8() { return next_ != codeEnd_ ? *next_++ : fetchSlowly(); }
    uint32_t fetch16();
    uint32_t fetch32();
    template <class T> T fetch();
    void setIp(uint32_t ip); // Without a check
    void jumpTo(uint32_t ip); // Within the segment
    void jumpRelative(int32_t distance);

    // ---- Operands ----
    uint8_t dataSegment(uint8_t segment) const { return prefix_.segment ? prefix_.segment - 1 : segment; }
    template <class T> T reg(uint8_t index) const;
    template <class T> void setReg(uint8_t index, T value);
    void decode();
    void decodeWide();
    void decodeNarrow();
    void decodeSlowly();
    void decodeMemory() { decode(); if (modrm_ >= 0xc0) invalid(); }
    template <class T> T readOperand();
    template <class T> void writeOperand(T value);
    template <class T> T modifyOperand();
    template <class T> void writeBack(T value);
    template <class T> void push(T value);
    template <class T> T pop();
    void pushWord(uint32_t value) { if (prefix_.wide) push<uint32_t>(value); else push<uint16_t>(value); }
    uint32_t popWord() { return prefix_.wide ? pop<uint32_t>() : pop<uint16_t>(); }
    void pushSegment(uint8_t index);
    uint16_t popSegment();
    void setStack(uint32_t pointer) { r_[SP] = stackWide_ ? pointer : (r_[SP] & 0xffff0000u) | (pointer & 0xffff); }

    // ---- Calculations ----
    bool carry() const { return carry_ >> 31; }
    bool overflow() const { return (carry_ ^ carry_ << 1) >> 31; }
    void setCarry(bool carry, bool overflow) { carry_ = static_cast<uint32_t>(carry) << 31 | static_cast<uint32_t>(carry != overflow) << 30; }
    bool condition(uint8_t code) const;
    template <class T> void setResult(T value);
    template <class T> T add(T a, T b, uint32_t carry);
    template <class T> T subtract(T a, T b, uint32_t carry);
    template <class T> T logic(T value);
    template <class T> T calculate(uint8_t operation, T a, T b);
    template <class T> T count(T value, bool isDown); // INC and DEC
    template <class T> T shift(uint8_t operation, T value, uint8_t count);
    template <class T> void shiftDouble(bool isRight, uint8_t count);
    template <class T> void group3();
    template <class T> void multiplySigned(uint8_t index, T a, T b);
    template <class T> void bitTest(uint8_t operation, bool isImmediate);
    template <class T> void bitScan(bool isReverse);
    void adjust(uint8_t opcode);

    // ---- Groups of instructions ----
    template <class T> void toMemory(uint8_t operation);
    template <class T> void toRegister(uint8_t operation);
    template <class T> void toAccumulator(uint8_t operation);
    template <class T> void immediate(uint8_t operation, T value);
    template <class T> void string(uint8_t operation);
    template <class T> void stringPort(bool isOut);
    template <class T> void group5();
    template <class T> void enter();
    template <class T> void leave();
    template <class T> void exchange();
    template <class T> void compareExchange();
    template <class T> void exchangeAdd();
    template <class T> void loadFar(uint8_t segment);
    template <class T> void checkBounds();
    template <class T> void copyRun(uint8_t segment, uint32_t mask, uint32_t &count, bool isFill);
    void checkLock(uint8_t opcode);
    uint8_t readPrefixes(uint8_t opcode);
    void executeExtended();
    void executeLoop();
    bool handleAttention();
    void executeSystem(uint8_t opcode);
    void halt();
    void coprocessor(uint8_t opcode);

    // ---- System ----
    void updateLimits(uint8_t segment);
    void updateLevel(uint8_t level);
    void updateCode();
    void setRealSegment(uint8_t segment, uint16_t selector);
    void setDescriptor(uint8_t segment, uint16_t selector, uint32_t low, uint32_t high);
    void loadSegment(uint8_t segment, uint16_t selector, uint8_t errorNumber = PROTECTION_FAULT);
    void loadStack(uint16_t selector, uint8_t level, uint8_t errorNumber);
    void enterCode(uint16_t selector, uint32_t low, uint32_t high, uint8_t level);
    bool readDescriptor(uint16_t selector, uint32_t &low, uint32_t &high);
    void requireDescriptor(uint16_t selector, uint32_t &low, uint32_t &high, uint8_t errorNumber = PROTECTION_FAULT);
    void markAccessed(uint16_t selector, uint32_t high);
    uint32_t descriptorAddress(uint16_t selector) const;
    void farTransfer(uint16_t selector, uint32_t offset, bool isCall);
    void callGate(uint16_t selector, uint32_t low, uint32_t high, bool isCall);
    void farReturn(uint32_t size);
    void interruptReturn();
    void returnTo(uint16_t selector, uint32_t ip, uint32_t size);
    // The kind of interrupt decides which rights are checked, and what an error says
    enum class Source : uint8_t { Program, Exception, Device };
    void interrupt(uint8_t number, Source source, bool hasError = false, uint32_t error = 0);
    void interruptThroughGate(uint8_t number, Source source, bool hasError, uint32_t error);
    enum class Switch : uint8_t { Jump, Call, Return };
    void switchTask(uint16_t selector, uint32_t low, uint32_t high, Switch kind, bool hasError = false, uint32_t error = 0);
    void readTaskStack(uint8_t level, uint16_t &selector, uint32_t &pointer);
    void changeFlags(uint32_t value, bool isWide, uint8_t level);
    void popFlags();
    void setControl(uint8_t index, uint32_t value);
    void moveSpecial(uint8_t opcode);
    void group6();
    void group7();
    void inspect(uint8_t opcode);
    void verify(uint16_t selector, bool isWrite);
    void setZero(bool isZero) { zero_ = isZero ? 0 : 1; }
    void adjustLevel();
    bool isVisible(uint16_t selector, uint32_t high) const;
    void requirePort(uint16_t port, uint32_t size);
    void requireIopl();
    template <class T> T readPort(uint16_t port);
    template <class T> void writePort(uint16_t port, T value);
    uint8_t privilege() const { return control_ >> 12 & 3; }
};
}
