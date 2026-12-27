// Compares the CPU with a real one, see singlestep.py. Without a file, it only runs a few
// instructions, also in protected mode.
// Usage: cpu_test [tests.bin]
#define X86_RAM_SIZE (16u * 1024 * 1024)
#define X86_ROM_START 1u
#define X86_ROM_END 0u
#define X86_VIDEO_SIZE 0u
#include "../src/cpu.cpp"
#include "../src/system.cpp"
#include "../src/ram.cpp"
#include <map>
#include <string>
#include "check.h"
#include "memorycard.h"

using namespace x86;
struct NoBus : Bus {
    uint8_t in(uint16_t) override { return 0xff; }
    void out(uint16_t, uint8_t) override {}
    uint8_t acknowledge() override { return 8; }
    void bios(uint8_t) override {}
};
static RamPager ram;
static NoBus bus;
static Cpu cpu(ram, bus);

static bool runTests(const char *path) {
    enum { CR0, CR3, EAX, EIP = 16, EFLAGS, DR6, DR7, REGISTERS };
    static const char *const names[] = {"cr0", "cr3", "eax", "ebx", "ecx", "edx", "esi", "edi", "ebp", "esp", "cs", "ds", "es", "fs", "gs", "ss", "eip", "eflags", "dr6", "dr7"};
    static const Register order[] = {AX, BX, CX, DX, SI, DI, BP, SP};
    static const Segment segments[] = {CS, DS, ES, FS, GS, SS};
    struct Test { char name[16]; uint32_t before[REGISTERS], after[REGISTERS], mask[REGISTERS], flagsAt; uint16_t writes, reads; } test;
    struct __attribute__((packed)) Byte { uint32_t address; uint8_t value; };
    static_assert(sizeof(Byte) == 5);
    FILE *file = std::fopen(path, "rb");
    CHECK(file);
    std::map<std::string, std::pair<int, int>> results;
    int failures = 0, total = 0;
    while (std::fread(&test, sizeof(test), 1, file) == 1) {
        std::vector<Byte> first(test.writes), last(test.reads);
        CHECK(std::fread(first.data(), 5, first.size(), file) == first.size() && std::fread(last.data(), 5, last.size(), file) == last.size());
        for (const Byte &byte : first) ram.write8(byte.address, byte.value);
        cpu.reset();
        for (int i = 0; i < 8; ++i) cpu.set32(order[i], test.before[EAX + i]);
        for (int i = 0; i < 6; ++i) cpu.set(segments[i], test.before[10 + i]);
        cpu.jump(test.before[10], test.before[EIP]);
        cpu.setFlags(test.before[EFLAGS] & ~(TF | VM));
        cpu.run(1);
        // The real one runs a HLT after that, if it is still in the segment
        if (!cpu.halted() && cpu.ip() > 0xffff) cpu.run(1);
        uint32_t now[REGISTERS]{};
        for (int i = 0; i < 8; ++i) now[EAX + i] = cpu.get32(order[i]);
        for (int i = 0; i < 6; ++i) now[10 + i] = cpu.get(segments[i]);
        now[EIP] = cpu.ip() + (cpu.halted() ? 0 : 1);
        now[EFLAGS] = cpu.flags();
        std::string wrong;
        char text[80];
        for (int i = EAX; i < DR6; ++i) {
            const uint32_t mask = test.mask[i] & (i >= 10 && i < EIP ? 0xffff : i == EFLAGS ? 0x3ffff & ~TF : ~0u);
            if ((now[i] ^ test.after[i]) & mask) {
                std::snprintf(text, sizeof(text), " %s %x not %x (was %x)", names[i], now[i], test.after[i], test.before[i]);
                wrong += text;
            }
        }
        for (const Byte &byte : last) {
            const uint8_t value = ram.read8(byte.address);
            const uint32_t part = byte.address - test.flagsAt; // An interrupt stores flags that may not be defined
            const uint8_t mask = part < 2 ? (test.mask[EFLAGS] & ~TF) >> part * 8 : 0xff;
            if ((value ^ byte.value) & mask) { std::snprintf(text, sizeof(text), " [%05x] %02x not %02x", byte.address, value, byte.value); wrong += text; }
        }
        auto &entry = results[test.name];
        ++entry.first;
        ++total;
        if (!wrong.empty()) {
            ++failures;
            if (entry.second++ < 2) {
                std::printf("%s:%s |", test.name, wrong.c_str());
                const uint32_t start = test.before[10] * 16 + test.before[EIP];
                for (int i = 0; i < 12; ++i) for (const Byte &byte : first) if (byte.address == start + i) std::printf(" %02x", byte.value);
                std::printf(" | flags %x cx %x\n", test.before[EFLAGS] & 0x3ffff, test.before[4]);
            }
        }
    }
    std::fclose(file);
    for (auto &[name, entry] : results) if (entry.second) std::printf("%s: %d of %d are wrong\n", name.c_str(), entry.second, entry.first);
    std::printf("%d of %d tests with %zu kinds of instructions passed\n", total - failures, total, results.size());
    return failures == 0;
}

static void execute(std::initializer_list<uint8_t> code) {
    uint32_t address = 0x1000;
    for (uint8_t byte : code) ram.write8(address++, byte);
    cpu.jump(0, 0x1000);
    while (cpu.ip() != static_cast<uint16_t>(address)) { cpu.run(1); CHECK(ram.healthy()); }
}

static void put32(uint32_t address, uint32_t value) {
    for (int i = 0; i < 4; ++i) ram.write8(address + i, value >> i * 8);
}
static uint32_t get32(uint32_t address) { return ram.read16(address) | ram.read16(address + 2) << 16; }
static void put(uint32_t address, std::initializer_list<uint8_t> bytes) {
    for (uint8_t byte : bytes) ram.write8(address++, byte);
}

// Turns on protected mode and paging, and reads a page that is missing until the handler
// of the fault adds it
static void testProtectedMode() {
    cpu.reset();
    put(0x2000, {0x17, 0, 0x10, 0x20, 0, 0}); // GDT
    put(0x2008, {0xff, 0, 0, 0x21, 0, 0}); // IDT
    put32(0x2010, 0); put32(0x2014, 0);
    put32(0x2018, 0x0000ffff); put32(0x201c, 0x00cf9a00); // 8: code
    put32(0x2020, 0x0000ffff); put32(0x2024, 0x00cf9200); // 10h: data
    put32(0x2100 + 14 * 8, 0x00081200); put32(0x2100 + 14 * 8 + 4, 0x00008e00);
    for (uint32_t i = 0; i < 1024; ++i) { put32(0x9000 + i * 4, 0); put32(0xa000 + i * 4, i << 12 | 3); put32(0xb000 + i * 4, 0); }
    put32(0x9000, 0xa003); put32(0x9004, 0xb003);
    put32(0x5000, 0x12345678);
    put(0x1000, {0x0f, 0x01, 0x16, 0x00, 0x20, 0x0f, 0x01, 0x1e, 0x08, 0x20, // lgdt [2000h], lidt [2008h]
        0x66, 0xb8, 0x00, 0x90, 0, 0, 0x0f, 0x22, 0xd8, // mov eax, 9000h, mov cr3, eax
        0x66, 0xb8, 0x01, 0, 0, 0x80, 0x0f, 0x22, 0xc0, // mov eax, 80000001h, mov cr0, eax
        0x66, 0xea, 0x00, 0x11, 0, 0, 0x08, 0}); // jmp 8:1100h
    put(0x1100, {0x66, 0xb8, 0x10, 0, 0x8e, 0xd8, 0x8e, 0xd0, 0xbc, 0, 0x80, 0, 0, // mov ax, 10h, mov ds, ax, mov ss, ax, mov esp, 8000h
        0xa1, 0, 0, 0x40, 0, 0xa3, 0x08, 0x30, 0, 0, 0xf4, // mov eax, [400000h], mov [3008h], eax, hlt
        0xb8, 0x18, 0, 0, 0, 0x8e, 0xd8}); // mov eax, 18h, mov ds, eax: outside of the GDT, and there is no handler
    put(0x1200, {0x58, 0xa3, 0x00, 0x30, 0, 0, 0x0f, 0x20, 0xd0, 0xa3, 0x04, 0x30, 0, 0, // pop eax, mov [3000h], eax, mov eax, cr2, mov [3004h], eax
        0xc7, 0x05, 0, 0xb0, 0, 0, 0x03, 0x50, 0, 0, 0xcf}); // mov dword [b000h], 5003h, iret
    put32(0x3000, 99);
    cpu.jump(0, 0x1000);
    for (int i = 0; i < 100 && !cpu.halted(); ++i) cpu.run(1);
    CHECK(cpu.halted() && !cpu.isShutDown() && cpu.get(CS) == 8 && cpu.get32(SP) == 0x8000);
    CHECK(get32(0x3000) == 0 && get32(0x3004) == 0x400000 && get32(0x3008) == 0x12345678);
    CHECK((get32(0xb000) & 0x60) == 0x20 && (get32(0xa000 + 3 * 4) & 0x60) == 0x60); // Marked as read, and as written
    // A fault without a handler stops the CPU
    Cpu::State state = cpu.state();
    state.halted = false;
    cpu.setState(state);
    for (int i = 0; i < 10 && !cpu.isShutDown(); ++i) cpu.run(1);
    CHECK(cpu.isShutDown());
}

int main(int argc, char *argv[]) {
    CHECK(ram.open(1, false));
    cpu.reset();
    cpu.set(SP, 0x800);
    execute({0x6a, 0xfe, 0x5b, 0x68, 0x34, 0x12, 0x59}); // push -2, pop bx, push 1234h, pop cx
    CHECK(cpu.get(BX) == 0xfffe && cpu.get(CX) == 0x1234 && cpu.get(SP) == 0x800);
    execute({0x6b, 0xc3, 0xfd}); // imul ax, bx, -3
    CHECK(cpu.get(AX) == 6 && !(cpu.flags() & CF));
    execute({0x69, 0xc1, 0x00, 0x10}); // imul ax, cx, 1000h
    CHECK(cpu.get(AX) == 0x4000 && cpu.flags() & CF);
    execute({0xb8, 0x01, 0x80, 0xc1, 0xe0, 0x21}); // mov ax, 8001h, shl ax, 33
    CHECK(cpu.get(AX) == 2 && cpu.flags() & CF);
    cpu.set(BP, 0x5555);
    execute({0xc8, 0x10, 0x00, 0x00}); // enter 16, 0
    CHECK(cpu.get(BP) == 0x7fe && cpu.get(SP) == 0x7ee);
    execute({0xc9}); // leave
    CHECK(cpu.get(BP) == 0x5555 && cpu.get(SP) == 0x800);
    cpu.set(DI, 77);
    execute({0x60, 0xbf, 0x00, 0x00, 0x61}); // pusha, mov di, 0, popa
    CHECK(cpu.get(DI) == 77 && cpu.get(SP) == 0x800);
    // Instructions of the 486
    cpu.set32(SI, 0x12345678);
    execute({0x66, 0x0f, 0xce}); // bswap esi
    CHECK(cpu.get32(SI) == 0x78563412);
    ram.write16(0x3000, 5);
    cpu.set(AX, 5); cpu.set(CX, 9);
    execute({0xf0, 0x0f, 0xb1, 0x0e, 0x00, 0x30}); // lock cmpxchg [3000h], cx
    CHECK(ram.read16(0x3000) == 9 && cpu.get(AX) == 5 && cpu.flags() & ZF);
    execute({0x0f, 0xb1, 0x0e, 0x00, 0x30});
    CHECK(ram.read16(0x3000) == 9 && cpu.get(AX) == 9 && !(cpu.flags() & ZF));
    execute({0xf0, 0x0f, 0xc1, 0x0e, 0x00, 0x30}); // lock xadd [3000h], cx
    CHECK(ram.read16(0x3000) == 18 && cpu.get(CX) == 9);
    execute({0x0f, 0xc0, 0xe4}); // xadd ah, ah
    CHECK(cpu.get(AX) == 9);
    // A repeated copy goes on after a part of it
    for (int i = 0; i < 3000; ++i) ram.write8(0x3000 + i, i);
    cpu.set(SI, 0x3000); cpu.set(DI, 0x5000); cpu.set(CX, 3000);
    execute({0xfc, 0xf3, 0xa4});
    CHECK(cpu.get(CX) == 0);
    for (int i = 0; i < 3000; ++i) CHECK(ram.read8(0x5000 + i) == (i & 0xff));
    testProtectedMode();
    if (argc > 1 && !runTests(argv[1])) return 1;
    std::puts("CPU of the PC passed");
}
