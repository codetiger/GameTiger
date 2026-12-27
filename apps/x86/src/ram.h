#pragma once
#include <stdint.h>
#include "fatfs/ff.h"

#ifndef X86_CACHE_PAGES
#define X86_CACHE_PAGES 160
#endif
#ifndef X86_RAM_SIZE
#define X86_RAM_SIZE (4u * 1024u * 1024u)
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

// The memory of the guest: 4 MiB in a file, with the pages in use in a cache. After that comes
// the memory of its graphics card, which only readable and writable can reach. All
// accesses must use this API. A pointer is only valid until the next access.
class RamPager {
public:
    static constexpr uint32_t kSize = X86_RAM_SIZE;
    static constexpr uint32_t kVideo = kSize, kVideoSize = 256 * 1024, kVideoState = kVideo + kVideoSize;
    static constexpr uint32_t kPageBits = 10, kPageSize = 1u << kPageBits;
    static constexpr uint32_t kPages = (kVideoState >> kPageBits) + 8; // One of the last is in use
    static constexpr uint32_t kCachePages = X86_CACHE_PAGES; // Up to 254
    static constexpr uint32_t kStateSize = 992; // Space for the state of the machine

    // Optional, before open
    void setSpare(SpareFlash *spare) { spare_ = spare; }
    // The id has to be the same to use the old contents again, see resumed
    bool open(uint32_t diskId, bool restore);
    // Whether open found the old contents, and the state that was stored with them
    bool resumed() const { return resumed_; }
    uint8_t *state() { return state_; } // Also for the one to store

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
    // Keeps the contents only if there is something in state
    bool close(uint32_t stateSize = 0, uint32_t diskId = 0);
    bool healthy() const { return healthy_; }

    // Called before a page leaves the cache, or is no longer marked as changed. Pointers to
    // pages are not valid after that.
    void (*replaced)(void *context) = nullptr;
    void *context = nullptr;

    uint32_t loads = 0, reads = 0, stores = 0, spared = 0, plain = 0; // For measuring
private:
    static constexpr uint8_t kUsed = 1, kDirty = 2, kMissing = 0xff;
    uint8_t slots_[kPages];
    uint8_t flags_[kCachePages];
    uint16_t pages_[kCachePages];
    uint32_t hand_ = 0;
    bool opened_ = false, healthy_ = true, resumed_ = false;
    FIL file_{};
#if FF_USE_FASTSEEK
    DWORD clusters_[64]; // Where the parts of the file are
#endif
    // Where a page is in the spare flash, or how often it was read from the card since its last change
    // A page with a single color or value has that instead, and is not on the card.
    static constexpr uint16_t kInSpare = 0x8000, kPlain = 0x4000, kPlanes = 0x100;
    uint16_t places_[kPages];
    SpareFlash *spare_ = nullptr;
    uint32_t spareNext_ = 0;
    uint8_t state_[kStateSize];
    uint8_t stored_[kPages >> 3]; // One bit for each page that is in the file. All others are empty.
    alignas(4) uint8_t data_[kCachePages][kPageSize];

    uint8_t *access(uint32_t address, uint8_t flags) {
        uint32_t slot = slots_[address >> kPageBits];
        if (slot == kMissing) slot = load(address >> kPageBits);
        flags_[slot] |= flags;
        return data_[slot] + (address & (kPageSize - 1));
    }
    uint32_t load(uint32_t page);
    bool store(uint32_t slot);
    bool write(uint32_t page, const uint8_t *data);
    // The mark for places_, or 0
    static uint16_t plainMark(const uint8_t *data);
    static void fillPlain(uint8_t *data, uint16_t mark);
    void keepInSpare(uint32_t page, const uint8_t *data);
    void forget() { if (replaced) replaced(context); }
    bool writeHeader(uint32_t magic, uint32_t size, uint32_t diskId);
};
}
