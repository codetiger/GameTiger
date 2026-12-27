// Connects the PC, which is written in C, with its memory
#include "ram.h"
extern "C" {
#include "tiny386/guestmem.h"
}

namespace x86 { extern RamPager ram; }

extern "C" {
guest_window guest_reads[GUEST_WINDOWS], guest_writes[GUEST_WINDOWS];

static_assert(GUEST_PAGE == x86::RamPager::kPageSize && GUEST_RAM_SIZE == x86::RamPager::kSize);
static_assert(VGA_RAM_BASE == x86::RamPager::kVideo && VGA_RAM_SIZE == x86::RamPager::kVideoSize);

static void forget(void *) {
    for (uint32_t i = 0; i < GUEST_WINDOWS; ++i) guest_reads[i].page = guest_writes[i].page = ~0u;
}

void guest_init() {
    x86::ram.replaced = forget;
    forget(nullptr);
}
uint8_t *guest_find(uint32_t address, int isWrite) {
    const uint32_t start = address & ~(GUEST_PAGE - 1);
    // A read also needs a new look after a write, and the other way around, so that the pager knows
    uint8_t *data = isWrite ? x86::ram.writable(start) : const_cast<uint8_t *>(x86::ram.readable(start));
    guest_window &window = (isWrite ? guest_writes : guest_reads)[(address >> 10) % GUEST_WINDOWS];
    window.page = address >> 10;
    window.data = data;
    return data + (address & (GUEST_PAGE - 1));
}
}
