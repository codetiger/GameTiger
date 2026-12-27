// The memory of the guest, which moves between the cache and a file
#include "../src/ram.cpp"
#include "check.h"
#include "memorycard.h"

static x86::RamPager ram;
constexpr uint32_t kSize = x86::RamPager::kSize;

int main() {
    CHECK(ram.open(1, false) && !ram.resumed());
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
    const char state[] = "state";
    const auto close = [&](uint32_t id) { std::memcpy(ram.state(), state, sizeof(state)); return ram.close(sizeof(state), id); };
    CHECK(close(1));
    std::memset(ram.state(), 0, sizeof(state));
    CHECK(ram.open(1, true) && ram.resumed() && std::memcmp(ram.state(), state, sizeof(state)) == 0);
    CHECK(ram.read8(5000) == 0x91 && ram.close());
    CHECK(ram.open(1, true) && !ram.resumed() && ram.read8(5000) == 0);
    ram.write8(5000, 1);
    CHECK(close(1));
    CHECK(ram.open(2, true) && !ram.resumed() && ram.read8(5000) == 0);
    CHECK(close(1));
    CHECK(ram.open(1, false) && !ram.resumed());
    CHECK(ram.close());

    // Pages with one value, or one color in four planes, only go to the card with the state
    CHECK(ram.open(1, false));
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
    CHECK(isFilled(1) && close(1) && ram.open(1, true) && ram.resumed() && isFilled(1));
    CHECK(ram.close());

    // Pages that are read often come from the spare flash, but never an old version. With
    // only a few blocks, it starts from the beginning again.
    static MemoryFlash flash;
    flash.count = 3;
    ram.setSpare(&flash);
    CHECK(ram.open(1, false));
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
    cardFails = true;
    for (uint32_t i = 0; i < kSize; i += x86::RamPager::kPageSize) ram.write8(i, 1);
    CHECK(!ram.healthy() && !close(1));
    std::puts("RAM of the PC passed");
}
