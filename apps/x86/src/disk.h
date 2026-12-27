#pragma once
#include <stdint.h>

namespace x86 {
// The image that the PC starts from
class Disk {
public:
    virtual ~Disk() = default;
    virtual uint32_t sectors() const = 0;
    virtual bool read(uint32_t sector, uint8_t *data, uint32_t count) = 0;
    virtual bool write(uint32_t sector, const uint8_t *data, uint32_t count) = 0;
};
}
