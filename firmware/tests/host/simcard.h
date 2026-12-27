#pragma once

// Stands in for the microSD card and its wires. Needs CHECK.

#include <stdint.h>
#include <string.h>
#include <deque>
#include <vector>

#include "drivers/sdbus.h"

enum CardType { CARD_NONE, CARD_OLD, CARD_SMALL, CARD_LARGE };

// Follows the SPI part of the SD specification, one byte at a time
struct SimulatedCard {
    CardType type = CARD_NONE;
    std::vector<uint8_t> data;
    // Faults
    int corruptReads = 0, corruptWrites = 0;
    int removeAfter = -1; // Bytes
    bool neverStarts = false;
    long writesToPowerCut = -1; // Sectors, -1 for never
    bool hasHighSpeed = false; // Set after insert
    int fastest = SD_BUS_HIGH; // Everything is damaged at a higher speed

    int speed = -1; // As SdBusSpeed, -1 at the start
    bool isHighSpeed = false;

    bool selected = false, idle = true, appCommand = false, checksums = false;
    int startCommands = 0, clocks = 0, multiReads = 0, multiWrites = 0;
    std::vector<uint8_t> packet;
    std::deque<uint8_t> output;
    bool reading = false, writing = false, writingMany = false;
    bool rejected = false; // A block, so only the command to stop may follow
    uint32_t sector = 0;

    void insert(CardType newType, uint32_t sectors) {
        *this = SimulatedCard();
        this->type = newType;
        this->data.assign((size_t)sectors * 512, 0);
    }

    // The slow and simple way, to check the driver against
    static uint32_t crc(const uint8_t *bytes, int size, int width, uint32_t polynomial) {
        uint32_t value = 0;
        for (int bit = 0; bit < size * 8; bit++) {
            bool in = bytes[bit / 8] >> (7 - bit % 8) & 1, top = value >> (width - 1) & 1;
            value = (value << 1 & ((1u << width) - 1)) ^ (in != top ? polynomial : 0);
        }
        return value;
    }

    void sendBlock(const uint8_t *bytes, int size) {
        this->output.insert(this->output.end(), {0xff, 0xff, 0xfe});
        size_t first = this->output.size();
        this->output.insert(this->output.end(), bytes, bytes + size);
        uint32_t sum = crc(bytes, size, 16, 0x1021);
        this->output.push_back(sum >> 8);
        this->output.push_back(sum);
        if(size == 512 && this->speed > this->fastest)
            this->output[first + 7] ^= 1;
        if(size == 512 && this->corruptReads > 0) {
            this->corruptReads--;
            this->output[first + 100] ^= 0x10;
        }
    }

    bool findSector(uint32_t argument) {
        CHECK(this->type == CARD_LARGE || argument % 512 == 0);
        this->sector = this->type == CARD_LARGE ? argument : argument / 512;
        return this->sector < this->data.size() / 512;
    }

    void sendCsd() {
        uint8_t csd[16] = {};
        csd[4] = this->hasHighSpeed ? 0x5b : 0x1b;
        uint32_t sectors = this->data.size() / 512;
        if(this->type == CARD_LARGE) {
            uint32_t size = sectors / 1024 - 1;
            csd[0] = 0x40;
            csd[7] = size >> 16;
            csd[8] = size >> 8;
            csd[9] = size;
        } else {
            // Blocks of 512 bytes in units of 2^(4+2)
            uint32_t size = sectors / 64 - 1;
            csd[5] = 9;
            csd[6] = size >> 10;
            csd[7] = size >> 2;
            csd[8] = size << 6;
            csd[9] = 4 >> 1;
            csd[10] = (4 & 1) << 7;
        }
        this->sendBlock(csd, sizeof(csd));
    }

    void command() {
        uint8_t number = this->packet[0] & 0x3f;
        uint32_t argument = this->packet[1] << 24 | this->packet[2] << 16 | this->packet[3] << 8 | this->packet[4];
        bool checked = this->checksums || number == 0 || number == 8;
        bool correct = this->packet[5] == (crc(this->packet.data(), 5, 7, 0x09) << 1 | 1);
        CHECK(correct || !checked);
        bool app = this->appCommand;
        this->appCommand = false;
        this->output.clear();
        this->output.push_back(0xff);
        uint8_t state = this->idle ? 1 : 0;

        if(this->reading || this->writingMany) {
            CHECK(number == 12);
            this->reading = this->writing = this->writingMany = this->rejected = false;
            this->output = {0x3f, 0xff, 0x00, 0x00, 0x00}; // One byte to skip, the response, busy
        } else if(number == 0) {
            CHECK(this->clocks >= 74);
            this->idle = true;
            this->isHighSpeed = false;
            this->output.push_back(1);
        } else if(number == 8 && this->type != CARD_OLD)
            this->output.insert(this->output.end(), {state, 0, 0, this->packet[3], this->packet[4]});
        else if(number == 59) {
            this->checksums = argument & 1;
            this->output.push_back(state);
        } else if(number == 55) {
            this->appCommand = true;
            this->output.push_back(state);
        } else if(number == 41 && app) {
            // Large cards only start if the driver says that it knows them
            bool known = this->type != CARD_LARGE || argument >> 30 & 1;
            if(++this->startCommands > 5 && known && !this->neverStarts)
                this->idle = false;
            this->output.push_back(this->idle ? 1 : 0);
        } else if(this->idle)
            this->output.push_back(5);
        else if(number == 58)
            this->output.insert(this->output.end(), {0, (uint8_t)(this->type == CARD_LARGE ? 0xc0 : 0x80), 0xff, 0x80, 0});
        else if(number == 16 && argument == 512)
            this->output.push_back(0);
        else if(number == 9) {
            this->output.push_back(0);
            this->sendCsd();
        } else if(number == 6 && this->hasHighSpeed) {
            uint8_t status[64] = {};
            CHECK(argument == 0x80fffff1);
            status[16] = 1;
            this->isHighSpeed = true;
            this->output.push_back(0);
            this->sendBlock(status, sizeof(status));
        } else if(number == 13)
            this->output.insert(this->output.end(), {0, 0});
        else if((number == 17 || number == 18 || number == 24 || number == 25) && this->findSector(argument)) {
            this->output.push_back(0);
            if(number == 17)
                this->sendBlock(&this->data[this->sector * 512], 512);
            this->reading = number == 18;
            this->multiReads += this->reading;
            this->writingMany = number == 25;
            this->multiWrites += this->writingMany;
            this->writing = number == 24 || this->writingMany;
        } else
            this->output.push_back(4);
    }

    void receiveWrite(uint8_t in) {
        if(this->packet.empty() && this->writingMany && in == 0xfd) {
            this->writing = this->writingMany = false;
            this->output = {0xff, 0, 0};
            return;
        }
        if(this->packet.empty() && in != (this->writingMany ? 0xfc : 0xfe)) {
            CHECK(in == 0xff);
            return;
        }
        this->packet.push_back(in);
        if(this->packet.size() < 1 + 512 + 2)
            return;
        if(this->writesToPowerCut == 0) {
            this->type = CARD_NONE;
            this->writing = this->writingMany = false;
            this->idle = true;
            this->packet.clear();
            return;
        }
        if(this->writesToPowerCut > 0)
            this->writesToPowerCut--;
        if(this->corruptWrites > 0) {
            this->corruptWrites--;
            this->packet[200] ^= 1;
        }
        if(this->speed > this->fastest)
            this->packet[300] ^= 1;
        bool correct = crc(&this->packet[1], 512, 16, 0x1021) == (uint32_t)(this->packet[513] << 8 | this->packet[514]);
        if(correct) {
            CHECK(this->sector < this->data.size() / 512);
            memcpy(&this->data[this->sector++ * 512], &this->packet[1], 512);
        }
        this->output = {(uint8_t)(correct ? 0xe5 : 0xeb), 0, 0, 0};
        this->packet.clear();
        this->writing = this->writingMany && correct;
        this->rejected = this->writingMany && !correct;
    }

    uint8_t transfer(uint8_t in) {
        if(this->type == CARD_NONE)
            return 0xff;
        if(this->removeAfter >= 0 && this->removeAfter-- == 0) {
            this->type = CARD_NONE;
            return 0xff;
        }
        if(!this->selected) {
            this->clocks += 8;
            return 0xff;
        }
        uint8_t out = 0xff;
        if(!this->output.empty()) {
            out = this->output.front();
            this->output.pop_front();
        } else if(this->reading && this->packet.empty()) {
            if(this->sector < this->data.size() / 512)
                this->sendBlock(&this->data[this->sector++ * 512], 512);
        }
        if(this->writing && this->output.empty())
            this->receiveWrite(in);
        else if(!this->packet.empty() || in >> 6 == 1) {
            // A command, which only a card that is not busy accepts
            CHECK(!this->rejected || !this->packet.empty() || in == (0x40 | 12));
            CHECK(this->reading || this->output.empty());
            this->packet.push_back(in);
            if(this->packet.size() == 6) {
                this->command();
                this->packet.clear();
            }
        }
        return out;
    }
};

static SimulatedCard card;
static uint64_t bytesSent;

void sdBusInit() { card.speed = -1; }
void sdBusSetSpeed(SdBusSpeed speed) {
    CHECK(speed != SD_BUS_HIGH || card.isHighSpeed);
    card.speed = speed;
}
uint32_t sdBusTimeMS() { return bytesSent / 50; } // As at 400 kHz

void sdBusSelect(bool selected) {
    card.selected = selected;
    card.packet.clear();
    if(!selected)
        card.output.clear();
}

static bool streamAllocated, streamOpen;
static std::deque<uint8_t> streamData;

void sdBusTransfer(const uint8_t *out, uint8_t *in, size_t size) {
    CHECK(!streamOpen);
    for (size_t i = 0; i < size; i++, bytesSent++) {
        uint8_t value = card.transfer(out ? out[i] : 0xff);
        if(in)
            in[i] = value;
    }
}

uint16_t sdBusSendBlock(const uint8_t *out, size_t size) {
    sdBusTransfer(out, NULL, size);
    return SimulatedCard::crc(out, size, 16, 0x1021);
}

uint16_t sdBusReceiveBlock(uint8_t *in, size_t size) {
    sdBusTransfer(NULL, in, size);
    return SimulatedCard::crc(in, size, 16, 0x1021);
}

void sdBusAllocateStream() { CHECK(!streamAllocated); streamAllocated = true; }
void sdBusFreeStream() { CHECK(streamAllocated && !streamOpen); streamAllocated = false; }

// Receives as much as possible, like the real one
static void fillStream() {
    for (; streamData.size() < 8191; bytesSent++)
        streamData.push_back(card.transfer(0xff));
}

void sdBusOpenStream() {
    CHECK(streamAllocated && !streamOpen);
    streamOpen = true;
    fillStream();
}

void sdBusCloseStream() {
    CHECK(streamOpen);
    streamOpen = false;
    streamData.clear();
}

uint8_t sdBusStreamByte() {
    CHECK(streamOpen);
    fillStream();
    uint8_t value = streamData.front();
    streamData.pop_front();
    return value;
}

uint16_t sdBusStreamBlock(uint8_t *in, size_t size) {
    for (size_t i = 0; i < size; i++)
        in[i] = sdBusStreamByte();
    return SimulatedCard::crc(in, size, 16, 0x1021);
}
