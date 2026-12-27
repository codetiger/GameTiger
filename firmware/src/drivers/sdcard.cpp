#include "drivers/sdcard.h"

#include <stdio.h>

#include "drivers/sdbus.h"

#define START_TIMEOUT_MS 1000
#define READ_TIMEOUT_MS 200
#define WRITE_TIMEOUT_MS 500
#define ATTEMPTS 3

#define CMD_RESET 0
#define CMD_SWITCH 6
#define CMD_CHECK_VOLTAGE 8
#define CMD_READ_CSD 9
#define CMD_STOP 12
#define CMD_STATUS 13
#define CMD_BLOCK_SIZE 16
#define CMD_READ 17
#define CMD_READ_MANY 18
#define CMD_WRITE 24
#define CMD_WRITE_MANY 25
#define CMD_APP 55
#define CMD_READ_OCR 58
#define CMD_USE_CHECKSUMS 59
#define APP_CMD_START 41

// Of the first group of functions, and no change of the others
#define SWITCH_TO_HIGH_SPEED 0x80fffff1

// Bits of a response
#define RESPONSE_IDLE 0x01
#define RESPONSE_UNKNOWN_COMMAND 0x04

#define DATA_START 0xfe
// For writes of more than one sector
#define DATA_START_MANY 0xfc
#define DATA_STOP_MANY 0xfd

static bool blockAddresses; // Cards of up to 2 GB count bytes instead
static uint32_t sectorCount;
static SdBusSpeed speed;

// Reading ahead: the card sends one sector after the other until it is told to stop
static bool canReadAhead, isStreaming;
static uint32_t nextSector; // After the last one that was read
static uint32_t streamedSectors;
// The buffer counts bytes with 32 bits, so start again long before that ends
#define MAX_STREAMED_SECTORS (1u << 22)

static uint8_t receive() {
    uint8_t value;
    sdBusTransfer(NULL, &value, 1);
    return value;
}

static void release() {
    sdBusSelect(false);
    receive(); // The card needs a few clock cycles to let go of the wire
}

// The card holds the wire low while it is busy
static bool waitReady(uint32_t timeout) {
    uint32_t start = sdBusTimeMS();
    do {
        if(receive() == 0xff)
            return true;
    } while(sdBusTimeMS() - start < timeout);
    return false;
}

static uint8_t checksum7(const uint8_t *data, int size) {
    uint8_t crc = 0;
    for (int i = 0; i < size; i++) {
        uint8_t value = data[i];
        for (int bit = 0; bit < 8; bit++, value <<= 1)
            crc = crc << 1 ^ (((crc << 1) ^ value) & 0x80 ? 0x09 : 0);
    }
    return crc << 1 | 1;
}

static uint8_t readResponse() {
    uint8_t response = 0xff;
    for (int i = 0; i < 10 && response & 0x80; i++)
        response = receive();
    return response;
}

// Leaves the card selected, as more data can follow
static uint8_t sendCommand(uint8_t command, uint32_t argument) {
    release();
    sdBusSelect(true);
    if(command != CMD_RESET && !waitReady(WRITE_TIMEOUT_MS))
        return 0xff;
    uint8_t packet[6] = {(uint8_t)(0x40 | command), (uint8_t)(argument >> 24), (uint8_t)(argument >> 16), (uint8_t)(argument >> 8), (uint8_t)argument};
    packet[5] = checksum7(packet, 5);
    sdBusTransfer(packet, NULL, sizeof(packet));
    return readResponse();
}

static bool receiveData(uint8_t *data, int size) {
    uint32_t start = sdBusTimeMS();
    uint8_t token;
    do {
        token = receive();
    } while(token == 0xff && sdBusTimeMS() - start < READ_TIMEOUT_MS);
    if(token != DATA_START)
        return false;
    uint8_t checksum[2];
    uint16_t crc = sdBusReceiveBlock(data, size);
    sdBusTransfer(NULL, checksum, sizeof(checksum));
    return crc == (checksum[0] << 8 | checksum[1]);
}

static uint32_t parseSectorCount(const uint8_t *csd) {
    if(csd[0] >> 6 == 1)
        return (((csd[7] & 0x3fu) << 16 | csd[8] << 8 | csd[9]) + 1) * 1024;
    uint32_t size = (csd[6] & 0x03) << 10 | csd[7] << 2 | csd[8] >> 6;
    int multiplier = (csd[9] & 0x03) << 1 | csd[10] >> 7;
    int blockBits = csd[5] & 0x0f;
    return (size + 1) << (multiplier + 2 + blockBits - 9);
}

static void setSpeed(SdBusSpeed newSpeed) {
    speed = newSpeed;
    sdBusSetSpeed(newSpeed);
}

// The wires may be too long or too noisy for the highest speed. Until the card is started
// again, use one that always worked.
static void slowDown() {
    if(speed == SD_BUS_SAFE)
        return;
    setSpeed(SD_BUS_SAFE);
    printf("[SDCard] Slower after an error\n");
}

// The card stays in this mode until it is started again. It also works with a slower clock.
static bool switchToHighSpeed(const uint8_t *csd) {
    uint8_t status[64];
    // Older cards do not have this class of commands
    if(!(csd[4] & 0x40))
        return false;
    bool ok = sendCommand(CMD_SWITCH, SWITCH_TO_HIGH_SPEED) == 0 && receiveData(status, sizeof(status));
    release(); // It changes within 8 clock cycles
    return ok && (status[16] & 0x0f) == 1;
}

static bool start() {
    sdBusInit();
    sdBusSelect(false);
    sdBusTransfer(NULL, NULL, 10); // Cards need 74 clock cycles to wake up

    uint8_t response = 0xff;
    for (int i = 0; i < 10 && response != RESPONSE_IDLE; i++)
        response = sendCommand(CMD_RESET, 0);
    if(response != RESPONSE_IDLE)
        return false;

    // Cards from before 2006 do not know this command
    bool newCard = false;
    response = sendCommand(CMD_CHECK_VOLTAGE, 0x1aa);
    if(!(response & RESPONSE_UNKNOWN_COMMAND)) {
        uint8_t echo[4];
        sdBusTransfer(NULL, echo, sizeof(echo));
        if(response != RESPONSE_IDLE || (echo[2] & 0x0f) != 1 || echo[3] != 0xaa)
            return false;
        newCard = true;
    }
    if(sendCommand(CMD_USE_CHECKSUMS, 1) != RESPONSE_IDLE)
        return false;

    uint32_t startTime = sdBusTimeMS();
    do {
        if(sendCommand(CMD_APP, 0) & ~RESPONSE_IDLE)
            return false;
        response = sendCommand(APP_CMD_START, newCard ? 1u << 30 : 0);
    } while(response == RESPONSE_IDLE && sdBusTimeMS() - startTime < START_TIMEOUT_MS);
    if(response != 0)
        return false;

    blockAddresses = false;
    if(newCard) {
        uint8_t ocr[4];
        if(sendCommand(CMD_READ_OCR, 0) != 0)
            return false;
        sdBusTransfer(NULL, ocr, sizeof(ocr));
        blockAddresses = ocr[0] & 0x40;
    }
    if(!blockAddresses && sendCommand(CMD_BLOCK_SIZE, SD_SECTOR_SIZE) != 0)
        return false;

    uint8_t csd[16];
    if(sendCommand(CMD_READ_CSD, 0) != 0 || !receiveData(csd, sizeof(csd)))
        return false;
    sectorCount = parseSectorCount(csd);
    setSpeed(SD_BUS_NORMAL);
    if(switchToHighSpeed(csd))
        setSpeed(SD_BUS_HIGH);
    return true;
}

static void stopTransfer() {
    uint8_t stop[7] = {0x40 | CMD_STOP, 0, 0, 0, 0, 0, 0xff};
    stop[5] = checksum7(stop, 5);
    sdBusTransfer(stop, NULL, sizeof(stop)); // Its last byte skips one that is not valid
    readResponse();
}

static void closeStream() {
    if(!isStreaming)
        return;
    isStreaming = false;
    sdBusCloseStream();
    stopTransfer();
    release();
}

bool sdInit() {
    closeStream();
    sectorCount = 0;
    bool ok = start();
    release();
    if(ok)
        printf("[SDCard] Found a card with %lu sectors, speed %d\n", (unsigned long)sectorCount, speed);
    return ok;
}

uint32_t sdGetSectorCount() {
    return sectorCount;
}

// Returns how many sectors were read before an error
static uint32_t tryRead(uint32_t sector, uint8_t *data, uint32_t count) {
    uint32_t done = 0;
    if(sendCommand(count > 1 ? CMD_READ_MANY : CMD_READ, blockAddresses ? sector : sector * SD_SECTOR_SIZE) == 0) {
        while(done < count && receiveData(data + done * SD_SECTOR_SIZE, SD_SECTOR_SIZE))
            done++;
        if(count > 1) {
            // The card is still sending, so do not wait until it is ready
            stopTransfer();
        }
    }
    release();
    return done;
}

static bool sendBlock(uint8_t token, const uint8_t *data) {
    uint8_t begin[2] = {0xff, token};
    sdBusTransfer(begin, NULL, sizeof(begin));
    uint16_t crc = sdBusSendBlock(data, SD_SECTOR_SIZE);
    uint8_t end[2] = {(uint8_t)(crc >> 8), (uint8_t)crc};
    sdBusTransfer(end, NULL, sizeof(end));
    return (receive() & 0x1f) == 0x05 && waitReady(WRITE_TIMEOUT_MS);
}

// Returns how many sectors were written before an error
static uint32_t tryWrite(uint32_t sector, const uint8_t *data, uint32_t count) {
    uint32_t done = 0;
    if(sendCommand(count > 1 ? CMD_WRITE_MANY : CMD_WRITE, blockAddresses ? sector : sector * SD_SECTOR_SIZE) == 0) {
        while(done < count && sendBlock(count > 1 ? DATA_START_MANY : DATA_START, data + done * SD_SECTOR_SIZE))
            done++;
        if(count > 1 && done == count) {
            uint8_t stop[2] = {DATA_STOP_MANY, 0xff};
            sdBusTransfer(stop, NULL, sizeof(stop));
        } else if(count > 1) {
            waitReady(WRITE_TIMEOUT_MS);
            stopTransfer();
        }
        // Errors while it stores the data only show up here
        if(sendCommand(CMD_STATUS, 0) != 0 || receive() != 0)
            done = 0;
    }
    release();
    return done;
}

bool sdRead(uint32_t sector, uint8_t *data, uint32_t count) {
    closeStream();
    if(sector >= sectorCount || count > sectorCount - sector)
        return false;
    for (int failures = 0; count > 0;) {
        uint32_t done = tryRead(sector, data, count);
        sector += done;
        data += done * SD_SECTOR_SIZE;
        count -= done;
        if(count > 0) {
            if(++failures == ATTEMPTS)
                return false;
            slowDown();
        }
    }
    return true;
}

bool sdWrite(uint32_t sector, const uint8_t *data, uint32_t count) {
    closeStream();
    if(sector >= sectorCount || count > sectorCount - sector)
        return false;
    for (int failures = 0; count > 0;) {
        uint32_t done = tryWrite(sector, data, count);
        sector += done;
        data += done * SD_SECTOR_SIZE;
        count -= done;
        if(count > 0) {
            if(++failures == ATTEMPTS)
                return false;
            slowDown();
        }
    }
    return true;
}

void sdStartReadAhead() {
    sdBusAllocateStream();
    canReadAhead = true;
    nextSector = UINT32_MAX;
}

void sdStopReadAhead() {
    closeStream();
    if(canReadAhead)
        sdBusFreeStream();
    canReadAhead = false;
}

static bool openStream(uint32_t sector) {
    if(sendCommand(CMD_READ_MANY, blockAddresses ? sector : sector * SD_SECTOR_SIZE) != 0) {
        release();
        return false;
    }
    sdBusOpenStream();
    isStreaming = true;
    streamedSectors = 0;
    return true;
}

static bool streamSector(uint8_t *data) {
    uint32_t start = sdBusTimeMS();
    uint8_t token;
    do {
        token = sdBusStreamByte();
    } while(token == 0xff && sdBusTimeMS() - start < READ_TIMEOUT_MS);
    if(token != DATA_START)
        return false;
    uint16_t crc = sdBusStreamBlock(data, SD_SECTOR_SIZE);
    uint8_t high = sdBusStreamByte();
    streamedSectors++;
    return crc == (high << 8 | sdBusStreamByte());
}

bool sdReadAhead(uint32_t sector, uint8_t *data, uint32_t count) {
    if(sector >= sectorCount || count > sectorCount - sector)
        return false;
    const bool inOrder = sector == nextSector;
    nextSector = sector + count;
    if(!inOrder || streamedSectors >= MAX_STREAMED_SECTORS)
        closeStream();
    // Only start with the second read in order, as stopping takes time as well
    if(canReadAhead && inOrder && (isStreaming || openStream(sector)))
        while(count > 0 && streamSector(data)) {
            sector++;
            data += SD_SECTOR_SIZE;
            count--;
        }
    if(count == 0)
        return true;
    // Not in order, or after an error
    if(isStreaming) {
        closeStream();
        slowDown();
    }
    return sdRead(sector, data, count);
}
