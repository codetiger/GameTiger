// Runs the microSD card driver and FatFs on a computer, with a simulated card.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

#include "drivers/sdcard.h"
#include "engine/storage.h"
#include "fatfs/ff.h"

#define CHECK(condition) \
    do { if(!(condition)) { fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); exit(1); } } while(0)

#include "simcard.h"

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
    CHECK(card.multiReads == 3 && card.multiWrites == 3);
    CHECK(!sdRead(cardSizes[type] - 4, read.data(), 5) && !sdWrite(cardSizes[type], data.data(), 1) && !sdRead(0xffffffff, read.data(), 2));

    // Bad connections are noticed and tried again, but not forever
    card.corruptReads = card.corruptWrites = 2;
    CHECK(sdWrite(50, data.data(), 5) && sdRead(50, read.data(), 5) && read == data);
    card.corruptReads = card.corruptWrites = 1000;
    CHECK(!sdRead(50, read.data(), 5) && !sdRead(50, read.data(), 1) && !sdWrite(50, data.data(), 5));
    card.corruptReads = card.corruptWrites = 0;
    CHECK(sdRead(50, read.data(), 5) && read == data);
}

static void testSpeed() {
    std::vector<uint8_t> data = makeData(5 * 512, 3), read(5 * 512);
    const auto start = [](bool hasHighSpeed, int fastest) {
        card.insert(CARD_LARGE, 4096);
        card.hasHighSpeed = hasHighSpeed;
        card.fastest = fastest;
        CHECK(sdInit());
    };
    const auto isWorking = [&] { return sdWrite(50, data.data(), 5) && sdRead(50, read.data(), 5) && read == data; };
    start(false, SD_BUS_HIGH);
    CHECK(card.speed == SD_BUS_NORMAL && isWorking() && card.speed == SD_BUS_NORMAL);
    start(true, SD_BUS_HIGH);
    CHECK(card.speed == SD_BUS_HIGH && isWorking() && card.speed == SD_BUS_HIGH);
    // Slower if the wires are not good enough, whatever notices it first
    start(true, SD_BUS_SAFE);
    CHECK(isWorking() && card.speed == SD_BUS_SAFE);
    start(true, SD_BUS_SAFE);
    CHECK(sdRead(50, read.data(), 5) && card.speed == SD_BUS_SAFE && isWorking());
    start(true, SD_BUS_SAFE);
    sdStartReadAhead();
    CHECK(sdReadAhead(48, read.data(), 2) && sdReadAhead(50, read.data(), 5) && card.speed == SD_BUS_SAFE);
    sdStopReadAhead();
    start(true, SD_BUS_HIGH);
    sdStartReadAhead();
    CHECK(sdReadAhead(48, read.data(), 2) && sdReadAhead(50, read.data(), 5) && card.speed == SD_BUS_HIGH);
    card.corruptReads = 1;
    for (int i = 0; i < 10; ++i) CHECK(sdReadAhead(55 + i * 5, read.data(), 5) && memcmp(read.data(), &card.data[(55 + i * 5) * 512], 5 * 512) == 0);
    CHECK(card.speed == SD_BUS_SAFE);
    sdStopReadAhead();
    // Fast again after the next start
    CHECK(sdInit() && card.speed == SD_BUS_HIGH && isWorking());
}

static void testReadAhead(CardType type) {
    const uint32_t size = cardSizes[type];
    card.insert(type, size);
    card.data = makeData(card.data.size(), 3);
    CHECK(sdInit());
    sdStartReadAhead();
    uint8_t read[8 * 512];
    auto check = [&](uint32_t sector, uint32_t count) {
        memset(read, 0, sizeof(read));
        CHECK(sdReadAhead(sector, read, count) && memcmp(read, &card.data[sector * 512], count * 512) == 0);
    };

    // One command is enough for many reads in order
    for (uint32_t sector = 100; sector < 1100; sector += 4)
        check(sector, 4);
    CHECK(card.multiReads == 2);
    // Up to the end of the card
    for (uint32_t sector = size - 64; sector < size; sector += 4)
        check(sector, 4);
    CHECK(!sdReadAhead(size, read, 1) && !sdReadAhead(size - 1, read, 2));
    check(0, 4);

    // Mixed with everything else. The data is never older than the last write.
    uint32_t sector = 5000;
    for (int i = 0; i < 4000; i++) {
        uint32_t count = rand() % 8 + 1;
        if(rand() % 4 == 0)
            sector = 5000 + rand() % 64;
        if(rand() % 5 == 0) {
            std::vector<uint8_t> data = makeData(count * 512, i);
            srand(i * 7);
            CHECK(sdWrite(sector + rand() % 8, data.data(), count));
        } else if(rand() % 8 == 0)
            CHECK(sdRead(sector, read, count) && memcmp(read, &card.data[sector * 512], count * 512) == 0);
        else {
            card.corruptReads = rand() % 10 == 0;
            check(sector, count);
            sector += count;
        }
    }

    // Taken out, and put back
    card.corruptReads = 0;
    check(10, 4);
    check(14, 4);
    std::vector<uint8_t> data = card.data;
    card.type = CARD_NONE;
    bool ok = true;
    for (int i = 0; i < 10 && ok; i++) // Some sectors were already read
        ok = sdReadAhead(18 + i * 4, read, 4);
    CHECK(!ok);
    card.insert(type, size);
    card.data = data;
    CHECK(sdInit());
    check(10, 4);
    check(14, 4);
    sdStopReadAhead();
    CHECK(!streamAllocated && sdRead(20, read, 4));
    check(24, 4); // Still works, but slower
    check(28, 4);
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
        testReadAhead(type);
        testFiles(type);
    }
    testSpeed();
    testFaults();
    fprintf(stderr, "SD card passed\n");
    return 0;
}
