#pragma once
#include "ram.h"

namespace x86 {
// Of this program, from its header. It is different for each version.
uint32_t programChecksum();

// The part of the flash after this program, up to the block in which the firmware notes
// which one it is. The firmware replaces all of it with the next game.
class ProgramFlash : public SpareFlash {
public:
    uint32_t blocks() const override;
    void erase(uint32_t block) override;
    bool write(uint32_t page, const uint8_t *data) override;
    const uint8_t *read(uint32_t page) const override;
};
}
