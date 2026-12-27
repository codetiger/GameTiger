// The memory of the guest, which moves between the cache and a file
#include "../src/ram.cpp"
#include "check.h"
#include "memorycard.h"

static x86::RamPager ram;
constexpr uint32_t kSize = x86::RamPager::kSize;

int main() {
    CHECK(!x86::RamPager::hasFile() && ram.open(1) && !ram.resumed() && x86::RamPager::hasFile());
    CHECK(ram.read32(0) == 0 && ram.read8(kSize) == 0xff);
    // Also across pages, and with more pages than the cache has
    ram.write32(x86::RamPager::kPageSize - 2, 0x11223344);
    for (uint32_t i = 0; i + 4 <= kSize; i += 1021) ram.write16(i, i * 7);
    for (int round = 0; round < 2; ++round)
        for (uint32_t i = 0; i + 4 <= kSize; i += 1021) CHECK(ram.read16(i) == static_cast<uint16_t>(i * 7));
    CHECK(ram.healthy() && ram.stores > 0);
    // Whoever keeps pointers hears about each change of the cache
    static int replaced;
    ram.replaced = [](void *) { ++replaced; };
    ram.write8(5000, 0x91);
    const uint32_t loads = ram.loads;
    replaced = 0;
    for (uint32_t i = 0; i < kSize; i += x86::RamPager::kPageSize) ram.read8(i);
    CHECK(ram.loads > loads && replaced == static_cast<int>(ram.loads - loads));
    ram.replaced = nullptr;

    // Only the same disk can go on, and only once
    char state[] = "state", loaded[sizeof(state)] = "";
    const auto close = [&](uint32_t id) { return ram.close(state, sizeof(state), id); };
    const auto open = [&](uint32_t id) { std::memset(loaded, 0, sizeof(loaded)); return ram.open(id, loaded, sizeof(loaded)); };
    CHECK(close(1));
    CHECK(open(1) && ram.resumed() && std::memcmp(loaded, state, sizeof(state)) == 0);
    CHECK(ram.read8(5000) == 0x91 && ram.close());
    CHECK(open(1) && !ram.resumed() && ram.read8(5000) == 0);
    ram.write8(5000, 1);
    CHECK(close(1));
    CHECK(open(2) && !ram.resumed() && ram.read8(5000) == 0);
    CHECK(close(1));
    CHECK(ram.open(1) && !ram.resumed());
    CHECK(ram.close());

    // Pages with one value, or one color in four planes, only go to the card with the state
    CHECK(ram.open(1));
    const uint8_t patterns[][4] = {{0, 0, 0, 0}, {7, 7, 7, 7}, {255, 0, 255, 0}, {1, 0, 0, 0}};
    constexpr uint32_t kPage = x86::RamPager::kPageSize, kPatterns = 400;
    const auto fill = [&](uint32_t add) {
        for (uint32_t i = 0; i < kPatterns * kPage; ++i) ram.write8(i, patterns[(i / kPage + add) % 4][i & 3]);
    };
    const auto isFilled = [&](uint32_t add) {
        for (uint32_t i = 0; i < kPatterns * kPage; ++i) if (ram.read8(i) != patterns[(i / kPage + add) % 4][i & 3]) return false;
        return true;
    };
    ram.plain = 0;
    fill(0);
    CHECK(isFilled(0) && ram.plain > 100);
    fill(1);
    CHECK(isFilled(1) && close(1) && open(1) && ram.resumed() && isFilled(1));
    CHECK(ram.close());

    // Pages that are read often come from the spare flash, but never an old version. With
    // only a few blocks, it starts from the beginning again.
    static MemoryFlash flash;
    flash.count = 3;
    ram.setSpare(&flash);
    CHECK(ram.open(1));
    constexpr uint32_t kPages = 600;
    static uint8_t expected[kPages];
    uint32_t random = 1;
    for (int i = 0; i < 60000; ++i) {
        random = random * 1103515245 + 12345;
        const uint32_t page = (random >> 16) % kPages, address = page * x86::RamPager::kPageSize + page;
        CHECK(ram.read8(address) == expected[page]);
        if ((random >> 8 & 63) == 0) ram.write8(address, ++expected[page]);
    }
    CHECK(ram.healthy() && ram.spared > 400 && flash.erased > 6);
    CHECK(ram.close());

    // Pages all over the memory, so that parts of the table come and go too. The log starts from
    // the beginning again several times, and is saved with any number of pages waiting.
    CHECK(ram.open(1));
    constexpr uint32_t kSpread = 30000;
    static uint8_t values[kSpread];
    const auto spread = [](uint32_t i) { return i * 7919 % (x86::RamPager::kSize / x86::RamPager::kPageSize) * x86::RamPager::kPageSize; };
    ram.tableReads = ram.tableStores = ram.logged = ram.moved = 0;
    for (int i = 0; i < 400000; ++i) {
        random = random * 1103515245 + 12345;
        // Some are used much more often, so they get into the spare flash
        const uint32_t page = (random >> 8) % (random >> 30 ? 300 : kSpread), address = spread(page);
        CHECK(ram.read8(address + 5) == values[page]);
        if ((random >> 4 & 7) == 0) { ram.write8(address + 5, ++values[page]); ram.write8(address + 900, page); }
        if (i % 20011 == 0) CHECK(close(1) && open(1) && ram.resumed());
    }
    CHECK(ram.tableReads > 1000 && ram.tableStores > 1000 && ram.logged > 5 * x86::RamPager::kLogPages && ram.moved > 1000);
    CHECK(close(1) && open(1) && ram.resumed());
    for (uint32_t i = 0; i < kSpread; ++i) CHECK(ram.read8(spread(i) + 5) == values[i]);
    cardFails = true;
    for (uint32_t i = 0; i < kSize; i += x86::RamPager::kPageSize) ram.write8(i, 1);
    CHECK(!ram.healthy() && !close(1));
    std::puts("RAM of the PC passed");
}
