#pragma once
#include <stdint.h>
#include "fatfs/ff.h"

#ifndef X86_CACHE_PAGES
#define X86_CACHE_PAGES 160
#endif
#ifndef X86_RAM_SIZE
#define X86_RAM_SIZE (512u * 1024u * 1024u)
#endif

#ifndef X86_SPARE_READS
#define X86_SPARE_READS 4
#endif

namespace x86 {
// Flash that nothing else uses. Reading it is much faster than the card, but writing takes
// longer, so it gets the pages that are read again and again without a change, such as the
// code of a system.
class SpareFlash {
public:
    static constexpr uint32_t kBlockPages = 64; // Of 1 KB, erased together
    virtual ~SpareFlash() = default;
    virtual uint32_t blocks() const = 0; // Up to 64
    virtual void erase(uint32_t block) = 0;
    // Returns whether it worked
    virtual bool write(uint32_t page, const uint8_t *data) = 0;
    virtual const uint8_t *read(uint32_t page) const = 0;
};

// The memory of the guest: 512 MiB in a file, with the pages in use in a cache. After that comes
// the memory of its graphics card, which only readable and writable can reach. All
// accesses must use this API. A pointer is only valid until the next access.
//
// Even two bytes for each page would not fit into the console. These places are in the same
// file, in a table. A cache has short lines of it, as systems use pages all over their memory:
// with longer ones, most accesses of the card would be for the table.
//
// Cards are slow at writing single pages in any order, but not at writing in order. So changed
// pages go to a log, a few at once. It is used in a circle: before a part of it is written again,
// the pages there that are still current move to their own places. These are few, as most pages
// change again before that.
class RamPager {
public:
    static constexpr uint32_t kSize = X86_RAM_SIZE;
    static constexpr uint32_t kVideo = kSize, kVideoSize = 2 * 1024 * 1024;
    static constexpr uint32_t kPageBits = 10, kPageSize = 1u << kPageBits;
    static constexpr uint32_t kPages = (kVideo + kVideoSize) >> kPageBits;
    static constexpr uint32_t kCachePages = X86_CACHE_PAGES; // Up to 254
    // The table: its sectors are what the card reads and writes
    static constexpr uint32_t kSectorSize = 512, kSectorPlaces = kSectorSize / 2, kTableSectors = (kPages + kSectorPlaces - 1) / kSectorPlaces;
    static constexpr uint32_t kStateSize = 15 * 1024; // Space for the state of the PC
    // The last page of each segment of the log says which pages the others are
    static constexpr uint32_t kLogPages = 8192, kLogSegment = 64, kLogGroup = 4;

    // Optional, before open
    void setSpare(SpareFlash *spare) { spare_ = spare; }
    // Whether the file is on the card. The first open creates it, which takes a while.
    static bool hasFile();
    // With a state, it goes on with the old contents if the id and the size are the same. The
    // state is only valid if resumed says so.
    bool open(uint32_t diskId, void *state = nullptr, uint32_t stateSize = 0);
    bool resumed() const { return resumed_; }

    // Within one page
    const uint8_t *readable(uint32_t address) { return access(address, kUsed); }
    uint8_t *writable(uint32_t address) { return access(address, kUsed | kDirty); }

    uint8_t read8(uint32_t address) { return address < kSize ? *readable(address) : 0xff; }
    uint16_t read16(uint32_t address) {
        if ((address & (kPageSize - 1)) != kPageSize - 1 && address < kSize) {
            const uint8_t *data = readable(address);
            return data[0] | data[1] << 8;
        }
        const uint8_t low = read8(address);
        return low | read8(address + 1) << 8;
    }
    void write8(uint32_t address, uint8_t value) { if (address < kSize) *writable(address) = value; }
    void write16(uint32_t address, uint16_t value) {
        if ((address & (kPageSize - 1)) != kPageSize - 1 && address < kSize) {
            uint8_t *data = writable(address);
            data[0] = value; data[1] = value >> 8;
        } else { write8(address, value); write8(address + 1, value >> 8); }
    }
    uint32_t read32(uint32_t address) { const uint32_t low = read16(address); return low | static_cast<uint32_t>(read16(address + 2)) << 16; }
    void write32(uint32_t address, uint32_t value) { write16(address, value); write16(address + 2, value >> 16); }

    bool flush();
    // Keeps the contents only with a state
    bool close(const void *state = nullptr, uint32_t stateSize = 0, uint32_t diskId = 0);
    bool healthy() const { return healthy_; }

    // Called before a page leaves the cache, or is no longer marked as changed. Pointers to
    // pages are not valid after that.
    void (*replaced)(void *context) = nullptr;
    void *context = nullptr;

    uint32_t loads = 0, reads = 0, stores = 0, spared = 0, plain = 0, tableReads = 0, tableStores = 0, logged = 0, moved = 0; // For measuring
private:
    static constexpr uint8_t kUsed = 1, kDirty = 2, kMissing = 0xff;
    static constexpr uint32_t kBuckets = 256, kNoPage = 0xffffffff;
    static constexpr uint32_t kLinePlaces = 16, kWays = 4, kSets = 128, kLines = kWays * kSets, kSectorLines = kSectorPlaces / kLinePlaces;
    static constexpr uint16_t kNoLine = 0xffff;
    // Finds the slot of a page: each bucket is a list of slots
    uint8_t buckets_[kBuckets], next_[kCachePages];
    uint8_t flags_[kCachePages];
    uint32_t pages_[kCachePages];
    uint32_t hand_ = 0;
    bool opened_ = false, healthy_ = true, resumed_ = false;
    FIL file_{};
#if FF_USE_FASTSEEK
    DWORD clusters_[64]; // Where the parts of the file are
#endif
    // The place of a page: 0 if it is empty, or in the spare flash with its number there, or in
    // its own place in the file with how often it was read since its last change. A page with a
    // single color or value has that instead. The highest three bits are 4 in the spare flash,
    // and from 5 to 7 in the log, which says how often it was read there.
    static constexpr uint16_t kInSpare = 0x8000, kPlain = 0x4000, kInFile = 0x2000, kPlanes = 0x100;
    static constexpr uint16_t kInLog = 0xa000, kReadInLog = 0x2000, kPosition = 0x1fff;
    static constexpr uint16_t kOnlyInSpare = 0x1000; // Its own place in the file has an old version
    static_assert(kLogPages <= kPosition + 1 && kLogPages % kLogSegment == 0 && kLogSegment % kLogGroup == 0);
    static_assert(64 * SpareFlash::kBlockPages <= kOnlyInSpare);
    static bool isInSpare(uint16_t place) { return place >> 13 == 4; }
    static bool isInLog(uint16_t place) { return place >= kInLog; }
    static bool isInSpare(uint16_t place, uint32_t number) { return isInSpare(place) && (place & (kOnlyInSpare - 1)) == number; }
    static bool isInLog(uint16_t place, uint32_t position) { return isInLog(place) && (place & kPosition) == position; }
    // Each line of the table can be in one of the ways of its set
    alignas(4) uint16_t places_[kLines][kLinePlaces];
    uint16_t lineNumbers_[kLines];
    uint8_t lineFlags_[kLines], setHands_[kSets];
    static_assert(kPages / kLinePlaces < kNoLine);
    uint8_t tableStored_[(kTableSectors + 7) >> 3]; // One bit for each sector that is in the file. The others are empty.
    SpareFlash *spare_ = nullptr;
    // The last page of each block in the spare flash says which pages the others are
    uint32_t spareNext_ = 0, owners_[SpareFlash::kBlockPages];
    uint64_t spareFull_ = 0; // One bit for each block
    // The next position in the log, and whether the rest of it was used before. The pages since
    // the last multiple of kLogGroup are not in the file yet.
    uint32_t logNext_ = 0, logOwners_[kLogSegment];
    bool logIsFull_ = false;
    alignas(4) uint8_t logData_[kLogGroup][kPageSize];
    alignas(4) uint8_t data_[kCachePages][kPageSize];

    static uint32_t bucket(uint32_t page) { return (page ^ page >> 8) & (kBuckets - 1); }
    uint8_t *access(uint32_t address, uint8_t flags) {
        const uint32_t page = address >> kPageBits;
        uint32_t slot = buckets_[bucket(page)];
        while (slot != kMissing && pages_[slot] != page) slot = next_[slot];
        if (slot == kMissing) slot = load(page);
        flags_[slot] |= flags;
        return data_[slot] + (address & (kPageSize - 1));
    }
    uint32_t load(uint32_t page);
    void release(uint32_t slot);
    bool store(uint32_t slot);
    bool transfer(uint64_t position, void *data, uint32_t size, bool isWrite);
    bool transferPage(uint32_t page, void *data, bool isWrite);
    static uint32_t setOf(uint32_t line) { return (line ^ line >> 7) & (kSets - 1); }
    // The cached line with the place of a page, or -1 after an error
    int findLine(uint32_t page);
    bool isStored(uint32_t sector) const { return tableStored_[sector >> 3] >> (sector & 7) & 1; }
    // Stores all changed lines of a sector
    bool storeSector(uint32_t sector);
    uint16_t place(uint32_t page);
    void setPlace(uint32_t page, uint16_t place);
    // The mark for a place, or 0
    static uint16_t plainMark(const uint8_t *data);
    static void fillPlain(uint8_t *data, uint16_t mark);
    void keepInSpare(uint32_t page, const uint8_t *data, bool isInFile);
    bool leaveSpare(uint32_t block);
    static uint64_t logPosition(uint32_t position);
    bool addToLog(uint32_t page, const uint8_t *data);
    bool startSegment();
    bool readLog(uint32_t position, uint8_t *data);
    bool saveLog();
    bool loadLog();
    void forget() { if (replaced) replaced(context); }
    bool writeHeader(uint32_t magic, const void *state, uint32_t size, uint32_t diskId);
};
}
