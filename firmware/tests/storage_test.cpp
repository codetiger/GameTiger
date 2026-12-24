// Runs the microSD card driver and FatFs on a computer, with a simulated card.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <deque>
#include <vector>

#include "drivers/sdbus.h"
#include "drivers/sdcard.h"
#include "engine/storage.h"
#include "fatfs/ff.h"

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

enum CardType { CARD_NONE, CARD_OLD, CARD_SMALL, CARD_LARGE };

// Follows the SPI part of the SD specification, one byte at a time
struct SimulatedCard {
    CardType type = CARD_NONE;
    std::vector<uint8_t> data;
    // Faults
    int corruptReads = 0, corruptWrites = 0;
    int removeAfter = -1; // Bytes
    bool neverStarts = false;

    bool selected = false, idle = true, appCommand = false, checksums = false;
    int startCommands = 0, clocks = 0, multiReads = 0;
    std::vector<uint8_t> packet;
    std::deque<uint8_t> output;
    bool reading = false, writing = false;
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

        if(this->reading) {
            CHECK(number == 12);
            this->reading = false;
            this->output = {0x3f, 0xff, 0x00, 0x00, 0x00}; // One byte to skip, the response, busy
        } else if(number == 0) {
            CHECK(this->clocks >= 74);
            this->idle = true;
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
        } else if(number == 13)
            this->output.insert(this->output.end(), {0, 0});
        else if((number == 17 || number == 18 || number == 24) && this->findSector(argument)) {
            this->output.push_back(0);
            if(number == 17)
                this->sendBlock(&this->data[this->sector * 512], 512);
            this->reading = number == 18;
            this->multiReads += this->reading;
            this->writing = number == 24;
        } else
            this->output.push_back(4);
    }

    void receiveWrite(uint8_t in) {
        if(this->packet.empty() && in != 0xfe)
            return;
        this->packet.push_back(in);
        if(this->packet.size() < 1 + 512 + 2)
            return;
        if(this->corruptWrites > 0) {
            this->corruptWrites--;
            this->packet[200] ^= 1;
        }
        bool correct = crc(&this->packet[1], 512, 16, 0x1021) == (uint32_t)(this->packet[513] << 8 | this->packet[514]);
        if(correct)
            memcpy(&this->data[this->sector * 512], &this->packet[1], 512);
        this->output = {(uint8_t)(correct ? 0xe5 : 0xeb), 0, 0, 0};
        this->packet.clear();
        this->writing = false;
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

void sdBusInit() {}
void sdBusSetFast() {}
uint32_t sdBusTimeMS() { return bytesSent / 50; } // As at 400 kHz

void sdBusSelect(bool selected) {
    card.selected = selected;
    card.packet.clear();
    if(!selected)
        card.output.clear();
}

void sdBusTransfer(const uint8_t *out, uint8_t *in, size_t size) {
    for (size_t i = 0; i < size; i++, bytesSent++) {
        uint8_t value = card.transfer(out ? out[i] : 0xff);
        if(in)
            in[i] = value;
    }
}

static const uint32_t cardSizes[] = {0, 65536, 65536 * 2, 65536 * 4}; // In sectors, by type

static std::vector<uint8_t> makeData(size_t size, uint32_t seed) {
    std::vector<uint8_t> data(size);
    srand(seed);
    for (uint8_t &byte : data)
        byte = rand() >> 8;
    return data;
}

static void testCard(CardType type) {
    card.insert(type, cardSizes[type]);
    CHECK(sdInit() && sdGetSectorCount() == cardSizes[type]);

    std::vector<uint8_t> data = makeData(5 * 512, type), read(data.size());
    for (uint32_t sector : {0u, 1234u, cardSizes[type] - 5}) {
        CHECK(sdWrite(sector, data.data(), 5));
        CHECK(memcmp(&card.data[sector * 512], data.data(), data.size()) == 0);
        std::fill(read.begin(), read.end(), 0);
        CHECK(sdRead(sector, read.data(), 5) && read == data);
        CHECK(sdRead(sector + 1, read.data(), 1) && memcmp(read.data(), &data[512], 512) == 0);
    }
    CHECK(card.multiReads == 3);
    CHECK(!sdRead(cardSizes[type] - 4, read.data(), 5) && !sdWrite(cardSizes[type], data.data(), 1) && !sdRead(0xffffffff, read.data(), 2));

    // Bad connections are noticed and tried again, but not forever
    card.corruptReads = card.corruptWrites = 2;
    CHECK(sdWrite(50, data.data(), 5) && sdRead(50, read.data(), 5) && read == data);
    card.corruptReads = card.corruptWrites = 1000;
    CHECK(!sdRead(50, read.data(), 5) && !sdRead(50, read.data(), 1) && !sdWrite(50, data.data(), 5));
    card.corruptReads = card.corruptWrites = 0;
    CHECK(sdRead(50, read.data(), 5) && read == data);
}

static void testFaults() {
    card.insert(CARD_NONE, 0);
    CHECK(!sdInit() && sdGetSectorCount() == 0 && openStorage() == STORAGE_NO_CARD);

    card.insert(CARD_LARGE, cardSizes[CARD_LARGE]);
    card.neverStarts = true;
    uint32_t start = sdBusTimeMS();
    CHECK(!sdInit() && sdBusTimeMS() - start < 1500);

    // Taken out at any time
    uint8_t buffer[2 * 512];
    for (int bytes = 0; bytes < 3000; bytes += 7) {
        card.insert(CARD_LARGE, 1024);
        card.removeAfter = bytes;
        if(sdInit()) {
            sdRead(0, buffer, 2);
            sdWrite(0, buffer, 2);
        }
        // Works again once it is back
        card.insert(CARD_LARGE, 1024);
        CHECK(sdInit() && sdRead(0, buffer, 2));
    }
}

static void testFiles(CardType type) {
    card.insert(type, cardSizes[type]);
    CHECK(openStorage() == STORAGE_UNKNOWN_FORMAT);
    static uint8_t work[4096];
    MKFS_PARM format = {(BYTE)(type == CARD_LARGE ? FM_FAT32 : FM_FAT), 0, 0, 0, type == CARD_LARGE ? 512u : 0u};
    CHECK(f_mkfs("", &format, work, sizeof(work)) == FR_OK);
    CHECK(openStorage() == STORAGE_READY);

    const char *name = "/Games/Super Mario Bros. Deluxe (USA, Europe) (Rev 1).gbc";
    std::vector<uint8_t> data = makeData(100001, 7), read(data.size());
    FIL file;
    UINT size;
    CHECK(f_mkdir("/Games") == FR_OK);
    CHECK(f_open(&file, name, FA_WRITE | FA_CREATE_NEW) == FR_OK);
    CHECK(f_write(&file, data.data(), data.size(), &size) == FR_OK && size == data.size() && f_close(&file) == FR_OK);

    // As after a restart
    CHECK(openStorage() == STORAGE_READY);
    CHECK(f_open(&file, name, FA_READ) == FR_OK && f_size(&file) == data.size());
    CHECK(f_read(&file, read.data(), read.size(), &size) == FR_OK && size == data.size() && read == data);
    DIR folder;
    FILINFO info;
    CHECK(f_opendir(&folder, "/Games") == FR_OK && f_readdir(&folder, &info) == FR_OK);
    CHECK(strcmp(info.fname, strrchr(name, '/') + 1) == 0);

    card.corruptReads = 1000;
    CHECK(openStorage() == STORAGE_ERROR);
    card.type = CARD_NONE;
    CHECK(openStorage() == STORAGE_NO_CARD);
}

int main(int argc, char *argv[]) {
    if(!freopen("/dev/null", "w", stdout))
        return 1;
    for (CardType type : {CARD_OLD, CARD_SMALL, CARD_LARGE}) {
        testCard(type);
        testFiles(type);
    }
    testFaults();
    fprintf(stderr, "SD card passed\n");
    return 0;
}
