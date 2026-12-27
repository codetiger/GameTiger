#include "ram.h"
#include <cstring>

namespace x86 {
namespace {
constexpr const char *kRamPath = "/x86/tmp/ram.bin";
constexpr uint32_t kMagic = 0x4d415258u, kVersion = 11;
struct Header { uint32_t magic, version, size, diskId, stateSize, spareBlock, logNext, logIsFull; };
// The pages, the table and then the log
constexpr uint32_t kStoredSize = (RamPager::kTableSectors + 7) >> 3, kTableStart = RamPager::kPages << RamPager::kPageBits, kTableEnd = kTableStart + RamPager::kTableSectors * RamPager::kSectorSize;
constexpr uint32_t kHeaderSize = (sizeof(Header) + kStoredSize + RamPager::kStateSize + RamPager::kPageSize - 1) & ~(RamPager::kPageSize - 1); // Keeps each page in one piece on the card
// Each group of the log is in one piece on the card too
constexpr uint32_t kLogSize = RamPager::kLogGroup * RamPager::kPageSize, kLogStart = ((kHeaderSize + kTableEnd + kLogSize - 1) & ~(kLogSize - 1)) - kHeaderSize;
constexpr uint32_t kFileSize = kLogStart + RamPager::kLogPages * RamPager::kPageSize;
}

bool RamPager::writeHeader(uint32_t magic, const void *state, uint32_t size, uint32_t diskId) {
    const Header header{magic, kVersion, kSize, diskId, size, (spareNext_ / SpareFlash::kBlockPages + 16) & 63, logNext_, logIsFull_}; // Another part each time, to spread the wear
    auto write = [&](const void *data, uint32_t count) {
        UINT written = 0;
        return f_write(&file_, data, count, &written) == FR_OK && written == count;
    };
    return size <= kStateSize && f_lseek(&file_, 0) == FR_OK && write(&header, sizeof(header)) && write(tableStored_, kStoredSize) && (size == 0 || write(state, size));
}

bool RamPager::hasFile() {
    static FILINFO info; // Too large for the stack
    return f_stat(kRamPath, &info) == FR_OK && info.fsize == kHeaderSize + kFileSize;
}

bool RamPager::open(uint32_t diskId, void *state, uint32_t stateSize) {
    if (opened_) close();
    healthy_ = true;
    resumed_ = false;
    forget();
    hand_ = 0;
    std::memset(buckets_, kMissing, sizeof(buckets_));
    std::memset(flags_, 0, sizeof(flags_));
    std::memset(pages_, 0xff, sizeof(pages_));
    UINT count = 0;
    bool exists = f_open(&file_, kRamPath, FA_READ | FA_WRITE) == FR_OK;
    if (exists && f_size(&file_) != kHeaderSize + kFileSize) { f_close(&file_); exists = false; }
    spareNext_ = 0;
    spareFull_ = 0;
    logNext_ = 0;
    logIsFull_ = false;
    std::memset(logOwners_, 0xff, sizeof(logOwners_));
    std::memset(lineNumbers_, 0xff, sizeof(lineNumbers_));
    std::memset(lineFlags_, 0, sizeof(lineFlags_));
    std::memset(setHands_, 0, sizeof(setHands_));
    if (exists) {
        Header header{};
        const bool isKnown = f_read(&file_, &header, sizeof(header), &count) == FR_OK && count == sizeof(header) && header.version == kVersion;
        if (isKnown && spare_) spareNext_ = header.spareBlock % spare_->blocks() * SpareFlash::kBlockPages;
        resumed_ = state && isKnown && header.magic == kMagic && header.size == kSize && header.diskId == diskId &&
            header.stateSize == stateSize && f_read(&file_, tableStored_, kStoredSize, &count) == FR_OK &&
            count == kStoredSize && f_read(&file_, state, stateSize, &count) == FR_OK && count == stateSize;
        if (resumed_) {
            logNext_ = header.logNext;
            logIsFull_ = header.logIsFull;
            resumed_ = logNext_ < kLogPages && loadLog();
        }
        if (!resumed_) { logNext_ = 0; logIsFull_ = false; }
    }
    if (!exists) {
        if (f_open(&file_, kRamPath, FA_CREATE_ALWAYS | FA_READ | FA_WRITE) != FR_OK) return false;
#if FF_USE_EXPAND
        f_expand(&file_, kHeaderSize + kFileSize, 1); // In one piece if possible. Otherwise it grows below.
#endif
    }
    opened_ = true;
    // It is only valid again after closing it with a state
    if (!resumed_) std::memset(tableStored_, 0, sizeof(tableStored_));
    bool okay = writeHeader(0, nullptr, 0, 0);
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
bool RamPager::transfer(uint64_t position, void *data, uint32_t size, bool isWrite) {
    UINT count = 0;
    if (f_lseek(&file_, kHeaderSize + static_cast<FSIZE_t>(position)) != FR_OK) return false;
    return (isWrite ? f_write(&file_, data, size, &count) : f_read(&file_, data, size, &count)) == FR_OK && count == size;
}
bool RamPager::transferPage(uint32_t page, void *data, bool isWrite) {
    ++(isWrite ? stores : reads);
    return transfer(static_cast<uint64_t>(page) * kPageSize, data, kPageSize, isWrite);
}

// ---- Table ----

bool RamPager::storeSector(uint32_t sector) {
    alignas(4) uint16_t places[kSectorPlaces];
    const uint64_t position = kTableStart + static_cast<uint64_t>(sector) * kSectorSize;
    if (!isStored(sector)) std::memset(places, 0, sizeof(places));
    else {
        ++tableReads;
        if (!transfer(position, places, kSectorSize, false)) return false;
    }
    for (uint32_t i = 0; i < kSectorLines; ++i) {
        const uint32_t line = sector * kSectorLines + i, first = setOf(line) * kWays;
        for (uint32_t slot = first; slot < first + kWays; ++slot) {
            if (lineNumbers_[slot] != line || !(lineFlags_[slot] & kDirty)) continue;
            std::memcpy(places + i * kLinePlaces, places_[slot], sizeof(places_[slot]));
            lineFlags_[slot] &= ~kDirty;
        }
    }
    ++tableStores;
    if (!transfer(position, places, kSectorSize, true)) return false;
    tableStored_[sector >> 3] |= 1 << (sector & 7);
    return true;
}
int RamPager::findLine(uint32_t page) {
    const uint32_t line = page / kLinePlaces, set = setOf(line), first = set * kWays;
    for (uint32_t slot = first; slot < first + kWays; ++slot)
        if (lineNumbers_[slot] == line) { lineFlags_[slot] |= kUsed; return slot; }
    if (!healthy_) return -1;
    // Replaces one that was not used since the hand came by
    uint32_t slot;
    while (true) {
        slot = first + setHands_[set];
        setHands_[set] = (setHands_[set] + 1) % kWays;
        if (!(lineFlags_[slot] & kUsed)) break;
        lineFlags_[slot] &= ~kUsed;
    }
    if ((lineFlags_[slot] & kDirty) && !storeSector(lineNumbers_[slot] / kSectorLines)) { healthy_ = false; return -1; }
    lineNumbers_[slot] = kNoLine;
    lineFlags_[slot] = 0;
    if (!isStored(line / kSectorLines)) std::memset(places_[slot], 0, sizeof(places_[slot]));
    else {
        ++tableReads;
        if (!transfer(kTableStart + static_cast<uint64_t>(line) * sizeof(places_[slot]), places_[slot], sizeof(places_[slot]), false)) { healthy_ = false; return -1; }
    }
    lineNumbers_[slot] = line;
    lineFlags_[slot] = kUsed;
    return slot;
}
uint16_t RamPager::place(uint32_t page) {
    const int slot = findLine(page);
    return slot < 0 ? 0 : places_[slot][page % kLinePlaces];
}
void RamPager::setPlace(uint32_t page, uint16_t place) {
    const int slot = findLine(page);
    if (slot < 0) return;
    uint16_t &old = places_[slot][page % kLinePlaces];
    if (old == place) return;
    // Losing how often a page was read does not matter, so that needs no write
    const bool isSame = isInLog(place) ? isInLog(old, place & kPosition) : old >> 13 == 1 && place >> 13 == 1;
    if (!isSame) lineFlags_[slot] |= kDirty;
    old = place;
}

// ---- Log ----

uint64_t RamPager::logPosition(uint32_t position) { return kLogStart + static_cast<uint64_t>(position) * kPageSize; }
bool RamPager::readLog(uint32_t position, uint8_t *data) {
    const uint32_t group = position / kLogGroup, index = position % kLogGroup;
    if (group == logNext_ / kLogGroup && index < logNext_ % kLogGroup) { std::memcpy(data, logData_[index], kPageSize); return true; }
    ++reads;
    return transfer(logPosition(position), data, kPageSize, false);
}
// Makes room in the next segment. No page is waiting in logData_ at this time.
bool RamPager::startSegment() {
    std::memset(logOwners_, 0xff, sizeof(logOwners_));
    if (!logIsFull_) return true;
    uint32_t *owners = reinterpret_cast<uint32_t *>(logData_[0]);
    if (!readLog(logNext_ + kLogSegment - 1, logData_[0])) return false;
    for (uint32_t i = 0; i < kLogSegment - 1; ++i) {
        if (owners[i] >= kPages || !isInLog(place(owners[i]), logNext_ + i)) continue;
        if (!healthy_ || !readLog(logNext_ + i, logData_[1]) || !transferPage(owners[i], logData_[1], true)) return false;
        setPlace(owners[i], kInFile);
        ++moved;
    }
    return healthy_;
}
bool RamPager::addToLog(uint32_t page, const uint8_t *data) {
    if (logNext_ % kLogSegment == 0 && !startSegment()) return false;
    std::memcpy(logData_[logNext_ % kLogGroup], data, kPageSize);
    logOwners_[logNext_ % kLogSegment] = page;
    setPlace(page, kInLog | logNext_);
    ++logged;
    ++logNext_;
    if (logNext_ % kLogSegment == kLogSegment - 1) {
        uint8_t *last = logData_[kLogGroup - 1];
        std::memset(last, 0xff, kPageSize);
        std::memcpy(last, logOwners_, sizeof(logOwners_));
        ++logNext_;
    }
    if (logNext_ % kLogGroup) return healthy_;
    ++stores;
    if (!transfer(logPosition(logNext_ - kLogGroup), logData_, sizeof(logData_), true)) return false;
    if (logNext_ == kLogPages) { logNext_ = 0; logIsFull_ = true; }
    return healthy_;
}
// What is only in the memory of the console
bool RamPager::saveLog() {
    const uint32_t first = logNext_ / kLogGroup * kLogGroup;
    if (logNext_ % kLogSegment == 0) return true;
    if (logNext_ != first && !transfer(logPosition(first), logData_, sizeof(logData_), true)) return false;
    return transfer(logPosition(logNext_ / kLogSegment * kLogSegment + kLogSegment - 1), logOwners_, sizeof(logOwners_), true);
}
bool RamPager::loadLog() {
    const uint32_t first = logNext_ / kLogGroup * kLogGroup;
    if (logNext_ % kLogSegment == 0) return true;
    return transfer(logPosition(first), logData_, sizeof(logData_), false) &&
        transfer(logPosition(logNext_ / kLogSegment * kLogSegment + kLogSegment - 1), logOwners_, sizeof(logOwners_), false);
}

// ---- Cache ----

bool RamPager::store(uint32_t slot) {
    const uint32_t page = pages_[slot];
    const uint16_t mark = plainMark(data_[slot]);
    if (mark) {
        ++plain;
        setPlace(page, mark == kPlain ? 0 : mark); // Only zeros is the same as empty
    } else if (!addToLog(page, data_[slot])) return false;
    flags_[slot] &= ~kDirty;
    return healthy_;
}
void RamPager::release(uint32_t slot) {
    if (pages_[slot] == kNoPage) return;
    uint8_t *link = &buckets_[bucket(pages_[slot])];
    while (*link != slot) link = &next_[*link];
    *link = next_[slot];
    pages_[slot] = kNoPage;
    flags_[slot] = 0;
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
    release(slot);
    const uint16_t found = place(page);
    if (!healthy_) return slot;
    if (isInSpare(found)) std::memcpy(data_[slot], spare_->read(found & (kOnlyInSpare - 1)), kPageSize);
    else if (isInLog(found)) {
        if (!readLog(found & kPosition, data_[slot])) { healthy_ = false; return slot; }
        if (spare_ && (found >> 13) - 5 + 1 >= X86_SPARE_READS - 1) keepInSpare(page, data_[slot], false);
        else if (spare_) setPlace(page, found + kReadInLog);
    } else if (found & kPlain) fillPlain(data_[slot], found);
    else if (!found) std::memset(data_[slot], 0, kPageSize);
    else {
        if (!transferPage(page, data_[slot], false)) { healthy_ = false; return slot; }
        if (spare_ && (found & 0xff) + 1 >= X86_SPARE_READS) keepInSpare(page, data_[slot], true);
        else if (spare_) setPlace(page, found + 1);
    }
    pages_[slot] = page;
    uint8_t &first = buckets_[bucket(page)];
    next_[slot] = first;
    first = slot;
    return slot;
}

// Before a block of the spare flash is erased. A page that has changed since it was put there has
// another place.
bool RamPager::leaveSpare(uint32_t block) {
    for (uint32_t i = 0; i < SpareFlash::kBlockPages - 1; ++i) {
        const uint32_t page = owners_[i], number = block * SpareFlash::kBlockPages + i;
        const uint16_t found = page < kPages ? place(page) : 0;
        if (!isInSpare(found, number)) continue;
        if (!(found & kOnlyInSpare)) setPlace(page, kInFile);
        else if (!addToLog(page, spare_->read(number))) return false;
    }
    return healthy_;
}
// The spare flash is used in a circle, so the oldest pages make room
void RamPager::keepInSpare(uint32_t page, const uint8_t *data, bool isInFile) {
    constexpr uint32_t kOwners = SpareFlash::kBlockPages - 1;
    if (spareNext_ >= spare_->blocks() * SpareFlash::kBlockPages) spareNext_ = 0;
    const uint32_t block = spareNext_ / SpareFlash::kBlockPages, index = spareNext_ % SpareFlash::kBlockPages;
    if (index == 0) {
        if (spareFull_ >> block & 1) {
            std::memcpy(owners_, spare_->read(block * SpareFlash::kBlockPages + kOwners), sizeof(owners_));
            if (!leaveSpare(block)) { healthy_ = false; return; }
            spareFull_ &= ~(1ull << block);
        }
        std::memset(owners_, 0xff, sizeof(owners_));
        spare_->erase(block);
    }
    ++spared;
    // If it did not work, the page stays where it is
    if (spare_->write(spareNext_, data)) {
        owners_[index] = page;
        setPlace(page, kInSpare | (isInFile ? 0 : kOnlyInSpare) | spareNext_);
    }
    ++spareNext_;
    if (index + 1 < kOwners) return;
    // This one is full
    uint32_t last[kPageSize / 4];
    std::memset(last, 0xff, sizeof(last));
    std::memcpy(last, owners_, sizeof(owners_));
    // Without the list, nothing could find out later which pages were here
    if (!spare_->write(spareNext_, reinterpret_cast<const uint8_t *>(last)) && !leaveSpare(block)) healthy_ = false;
    spareFull_ |= 1ull << block;
    ++spareNext_;
}

bool RamPager::flush() {
    if (!opened_ || !healthy_) return false;
    forget();
    for (uint32_t slot = 0; slot < kCachePages; ++slot)
        if ((flags_[slot] & kDirty) && !store(slot)) { healthy_ = false; return false; }
    return f_sync(&file_) == FR_OK;
}

bool RamPager::close(const void *state, uint32_t stateSize, uint32_t diskId) {
    if (!opened_) return true;
    bool okay = true;
    if (state) {
        okay = flush() && saveLog();
        // The spare flash does not stay
        for (uint32_t slot = 0; okay && slot < kLines; ++slot)
            if (lineFlags_[slot] & kDirty) okay = storeSector(lineNumbers_[slot] / kSectorLines);
        std::memset(lineNumbers_, 0xff, sizeof(lineNumbers_));
        uint16_t (&places)[kSectorPlaces] = reinterpret_cast<uint16_t (&)[kSectorPlaces]>(places_);
        for (uint32_t sector = 0; okay && sector < kTableSectors; ++sector) {
            const uint64_t position = kTableStart + static_cast<uint64_t>(sector) * kSectorSize;
            if (!isStored(sector)) continue;
            okay = transfer(position, places, kSectorSize, false);
            bool isChanged = false;
            for (uint32_t i = 0; i < kSectorPlaces; ++i) {
                if (!okay || !isInSpare(places[i])) continue;
                if (places[i] & kOnlyInSpare) okay = transferPage(sector * kSectorPlaces + i, const_cast<uint8_t *>(spare_->read(places[i] & (kOnlyInSpare - 1))), true);
                places[i] = kInFile;
                isChanged = true;
            }
            if (isChanged) okay = transfer(position, places, kSectorSize, true);
        }
        okay = okay && writeHeader(kMagic, state, stateSize, diskId);
    }
    if (f_close(&file_) != FR_OK) okay = false;
    opened_ = false;
    forget();
    return okay;
}
}
