#include "ram.h"
#include <cstring>

namespace x86 {
namespace {
constexpr const char *kRamPath = "/x86/tmp/ram.bin";
constexpr uint32_t kMagic = 0x4d415258u, kVersion = 7;
struct Header { uint32_t magic, version, size, diskId, stateSize, spareBlock, pad[2]; };
constexpr uint32_t kMapSize = RamPager::kPages >> 3, kFileSize = RamPager::kPages << RamPager::kPageBits;
constexpr uint32_t kHeaderSize = (sizeof(Header) + kMapSize + RamPager::kStateSize + RamPager::kPageSize - 1) & ~(RamPager::kPageSize - 1); // Keeps each page in one piece on the card
}

bool RamPager::writeHeader(uint32_t magic, uint32_t size, uint32_t diskId) {
    const Header header{magic, kVersion, kSize, diskId, size, (spareNext_ / SpareFlash::kBlockPages + 16) & 63, {}}; // Another part each time, to spread the wear
    auto write = [&](const void *data, uint32_t count) {
        UINT written = 0;
        return f_write(&file_, data, count, &written) == FR_OK && written == count;
    };
    return size <= kStateSize && f_lseek(&file_, 0) == FR_OK && write(&header, sizeof(header)) && write(stored_, kMapSize) && write(state_, kStateSize);
}

bool RamPager::open(uint32_t diskId, bool restore) {
    if (opened_) close();
    healthy_ = true;
    resumed_ = false;
    forget();
    hand_ = 0;
    std::memset(slots_, kMissing, sizeof(slots_));
    std::memset(flags_, 0, sizeof(flags_));
    std::memset(pages_, 0xff, sizeof(pages_));
    UINT count = 0;
    bool exists = f_open(&file_, kRamPath, FA_READ | FA_WRITE) == FR_OK;
    if (exists && f_size(&file_) != kHeaderSize + kFileSize) { f_close(&file_); exists = false; }
    spareNext_ = 0;
    std::memset(places_, 0, sizeof(places_));
    if (exists) {
        Header header{};
        const bool isKnown = f_read(&file_, &header, sizeof(header), &count) == FR_OK && count == sizeof(header) && header.version == kVersion;
        if (isKnown && spare_) spareNext_ = header.spareBlock % spare_->blocks() * SpareFlash::kBlockPages;
        resumed_ = restore && isKnown && header.magic == kMagic && header.size == kSize && header.diskId == diskId &&
            header.stateSize <= kStateSize && f_read(&file_, stored_, kMapSize, &count) == FR_OK &&
            count == kMapSize && f_read(&file_, state_, kStateSize, &count) == FR_OK && count == kStateSize;
    }
    if (!exists && f_open(&file_, kRamPath, FA_CREATE_ALWAYS | FA_READ | FA_WRITE) != FR_OK) return false;
    opened_ = true;
    // It is only valid again after closing it with a state
    if (!resumed_) std::memset(stored_, 0, sizeof(stored_));
    bool okay = writeHeader(0, 0, 0);
    // Only makes the file large enough. What is in it does not matter.
    okay = okay && f_lseek(&file_, kHeaderSize + kFileSize) == FR_OK && f_size(&file_) == kHeaderSize + kFileSize;
    okay = okay && f_sync(&file_) == FR_OK;
#if FF_USE_FASTSEEK
    // Otherwise each seek reads the chain of clusters again
    if (okay) {
        clusters_[0] = sizeof(clusters_) / sizeof(clusters_[0]);
        file_.cltbl = clusters_;
        if (f_lseek(&file_, CREATE_LINKMAP) != FR_OK) file_.cltbl = nullptr;
    }
#endif
    if (!okay) { f_close(&file_); opened_ = false; }
    return okay;
}

// Either all bytes are the same, or each of the four planes of a picture is empty or full
uint16_t RamPager::plainMark(const uint8_t *data) {
    typedef uint32_t __attribute__((may_alias)) Word;
    const Word *words = reinterpret_cast<const Word *>(data);
    const uint32_t first = words[0];
    if (words[kPageSize / 4 - 1] != first) return 0;
    for (uint32_t i = 1; i < kPageSize / 4; ++i) if (words[i] != first) return 0;
    if (first == (first & 0xff) * 0x01010101u) return kPlain | (first & 0xff);
    uint32_t planes = 0;
    for (int i = 0; i < 4; ++i) {
        const uint8_t value = first >> i * 8;
        if (value != 0 && value != 0xff) return 0;
        planes |= (value & 1) << i;
    }
    return kPlain | kPlanes | planes;
}
void RamPager::fillPlain(uint8_t *data, uint16_t mark) {
    if (!(mark & kPlanes)) std::memset(data, mark & 0xff, kPageSize);
    else for (uint32_t i = 0; i < kPageSize; ++i) data[i] = mark >> (i & 3) & 1 ? 0xff : 0;
}
bool RamPager::write(uint32_t page, const uint8_t *data) {
    UINT count = 0;
    ++stores;
    if (f_lseek(&file_, kHeaderSize + static_cast<FSIZE_t>(page) * kPageSize) != FR_OK ||
        f_write(&file_, data, kPageSize, &count) != FR_OK || count != kPageSize) return false;
    places_[page] = 0;
    return true;
}
bool RamPager::store(uint32_t slot) {
    const uint32_t page = pages_[slot];
    const uint16_t mark = plainMark(data_[slot]);
    if (mark) { places_[page] = mark; ++plain; }
    else if (!write(page, data_[slot])) return false;
    flags_[slot] &= ~kDirty;
    stored_[page >> 3] |= 1 << (page & 7);
    return true;
}

// Replaces a page that was not used for a while: the hand goes around, and gives
// each used page a second chance
uint32_t RamPager::load(uint32_t page) {
    ++loads;
    // Whoever kept a pointer asks for it again, which also marks the pages in use
    forget();
    if (!opened_ || !healthy_) { healthy_ = false; return 0; }
    // Prefers pages that need no write, but only in the first round
    for (uint32_t steps = 0;; ++steps) {
        hand_ = hand_ + 1 < kCachePages ? hand_ + 1 : 0;
        uint8_t &flags = flags_[hand_];
        if (flags & kUsed) flags &= ~kUsed;
        else if (!(flags & kDirty) || steps >= kCachePages / 4) break;
    }
    const uint32_t slot = hand_;
    if ((flags_[slot] & kDirty) && !store(slot)) { healthy_ = false; return slot; }
    if (pages_[slot] != 0xffff) slots_[pages_[slot]] = kMissing;
    pages_[slot] = 0xffff;
    flags_[slot] = 0;
    UINT count = 0;
    if (!(stored_[page >> 3] & 1 << (page & 7))) std::memset(data_[slot], 0, kPageSize);
    else if (places_[page] & kPlain) fillPlain(data_[slot], places_[page]);
    else if (places_[page] & kInSpare) std::memcpy(data_[slot], spare_->read(places_[page] & ~kInSpare), kPageSize);
    else if (++reads, f_lseek(&file_, kHeaderSize + static_cast<FSIZE_t>(page) * kPageSize) != FR_OK ||
        f_read(&file_, data_[slot], kPageSize, &count) != FR_OK || count != kPageSize) { healthy_ = false; return slot; }
    else if (spare_ && ++places_[page] >= X86_SPARE_READS) keepInSpare(page, data_[slot]);
    pages_[slot] = page;
    slots_[page] = slot;
    return slot;
}

// The spare flash is used in a circle, so the oldest pages make room
void RamPager::keepInSpare(uint32_t page, const uint8_t *data) {
    if (spareNext_ >= spare_->blocks() * SpareFlash::kBlockPages) spareNext_ = 0;
    if (spareNext_ % SpareFlash::kBlockPages == 0) {
        const uint32_t block = spareNext_ / SpareFlash::kBlockPages;
        for (uint16_t &place : places_)
            if (place & kInSpare && (place & ~kInSpare) / SpareFlash::kBlockPages == block) place = 0;
        spare_->erase(block);
    }
    ++spared;
    places_[page] = spare_->write(spareNext_, data) ? kInSpare | spareNext_ : 0;
    ++spareNext_;
}

bool RamPager::flush() {
    if (!opened_ || !healthy_) return false;
    forget();
    for (uint32_t slot = 0; slot < kCachePages; ++slot)
        if ((flags_[slot] & kDirty) && !store(slot)) { healthy_ = false; return false; }
    return f_sync(&file_) == FR_OK;
}

bool RamPager::close(uint32_t stateSize, uint32_t diskId) {
    if (!opened_) return true;
    bool okay = true;
    if (stateSize) {
        okay = flush();
        // The first part of the cache is free now, for the pages that are not on the card
        for (uint32_t page = 0; okay && page < kPages; ++page) {
            if (!(places_[page] & kPlain)) continue;
            if (places_[page] == kPlain) stored_[page >> 3] &= ~(1 << (page & 7)); // Only zeros
            else { fillPlain(data_[0], places_[page]); okay = write(page, data_[0]); }
        }
        okay = okay && writeHeader(kMagic, stateSize, diskId);
    }
    if (f_close(&file_) != FR_OK) okay = false;
    opened_ = false;
    forget();
    return okay;
}
}
