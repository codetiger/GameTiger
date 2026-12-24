#pragma once

// The parts of the DMA that the frame buffer uses. A transfer is done at once,
// when its length is written.

#include <stdint.h>
#include <stdlib.h>
#include <algorithm>

#include "pico/platform.h"

#define DMA_CH0_CTRL_TRIG_BUSY_BITS 0x01000000

enum { DMA_SIZE_16 = 2 };

struct dma_channel_config {
    bool readIncrement = true, writeIncrement = false;
};

struct dma_channel_hw_t {
    uintptr_t read_addr = 0, write_addr = 0;
    uint32_t ctrl_trig = 0;
    dma_channel_config config;

    struct Trigger {
        dma_channel_hw_t *channel;
        void operator=(uint32_t count) {
            const uint16_t *src = (const uint16_t*)this->channel->read_addr;
            uint16_t *dest = (uint16_t*)this->channel->write_addr;
            if(!this->channel->config.writeIncrement)
                abort(); // Not used by the frame buffer
            if(this->channel->config.readIncrement)
                std::copy(src, src + count, dest);
            else
                std::fill(dest, dest + count, *src);
        }
    } al1_transfer_count_trig = {this};
};

struct FakeDma {
    dma_channel_hw_t ch[12];
    uint32_t ints1;
    uint claimed = 0;
};
inline FakeDma fakeDma;
#define dma_hw (&fakeDma)

inline uint dma_claim_unused_channel(bool) {
    if(fakeDma.claimed == 12)
        abort();
    return fakeDma.claimed++;
}
inline dma_channel_config dma_channel_get_default_config(uint) { return dma_channel_config(); }
inline void channel_config_set_transfer_data_size(dma_channel_config *, int) {}
inline void channel_config_set_read_increment(dma_channel_config *config, bool on) { config->readIncrement = on; }
inline void channel_config_set_write_increment(dma_channel_config *config, bool on) { config->writeIncrement = on; }
inline void dma_channel_set_config(uint channel, const dma_channel_config *config, bool) { fakeDma.ch[channel].config = *config; }
inline void dma_channel_set_read_addr(uint channel, const volatile void *address, bool) { fakeDma.ch[channel].read_addr = (uintptr_t)address; }
