#pragma once

// Makes small NES games for the tests

#include <stdint.h>
#include <string.h>
#include <vector>

struct NesRom {
    std::vector<uint8_t> file;
    size_t position; // In the file, where the next code goes

    // The code goes to the last 16 KB of the program, which starts at 0xc000
    NesRom(int mapper = 0, int prgUnits = 1, int chrUnits = 1, uint8_t flags = 0) {
        this->file.assign(16 + prgUnits * 0x4000 + chrUnits * 0x2000, 0);
        const uint8_t header[8] = {'N', 'E', 'S', 0x1a, (uint8_t)prgUnits, (uint8_t)chrUnits, (uint8_t)(mapper << 4 | flags), (uint8_t)(mapper & 0xf0)};
        memcpy(this->file.data(), header, sizeof(header));
        this->position = this->start();
        this->setVector(0xfffc, 0xc000);
        this->setVector(0xfffa, 0xff00);
        this->setVector(0xfffe, 0xff00);
        this->at(0xff00) = 0x40; // Returns at once
    }
    size_t start() const { return 16 + this->file[4] * 0x4000 - 0x4000; }
    uint8_t *chr() { return &this->file[16 + this->file[4] * 0x4000]; }
    uint8_t &at(int address) { return this->file[this->start() + address - 0xc000]; }
    int address() const { return 0xc000 + this->position - this->start(); }
    void setVector(int vector, int address) {
        this->at(vector) = address;
        this->at(vector + 1) = address >> 8;
    }
    NesRom &code(std::initializer_list<int> bytes) {
        for (int byte : bytes)
            this->file[this->position++] = byte;
        return *this;
    }
    // Writes a value to an address
    NesRom &store(int address, int value) { return this->code({0xa9, value, 0x8d, address & 0xff, address >> 8}); }
    NesRom &setPicture(int address) { return this->store(0x2006, address >> 8).store(0x2006, address & 0xff); }
    // Waits until the picture has ended, or until the sprite 0 bit is set (0x40)
    NesRom &waitFor(int bit) {
        if(bit == 0x80)
            return this->code({0x2c, 0x02, 0x20, 0x10, 0xfb});
        return this->code({0xa9, bit, 0x2c, 0x02, 0x20, 0xf0, 0xfb});
    }
    NesRom &stay() { return this->code({0x4c, this->address() & 0xff, this->address() >> 8}); }
};
