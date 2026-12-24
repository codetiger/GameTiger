#include "drivers/checksum.h"

#include "hardware/dma.h"

static uint32_t reverseBits(uint32_t value) {
    uint32_t result = 0;
    for (int i = 0; i < 32; i++, value >>= 1)
        result = result << 1 | (value & 1);
    return result;
}

uint32_t fastCrc32(const uint8_t *data, uint32_t size, uint32_t previous) {
    if(size == 0)
        return previous;
    static int channel = -1;
    if(channel < 0)
        channel = dma_claim_unused_channel(true);

    static uint32_t unused;
    dma_channel_config config = dma_channel_get_default_config(channel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_8);
    channel_config_set_read_increment(&config, true);
    channel_config_set_write_increment(&config, false);
    channel_config_set_sniff_enable(&config, true);

    // The unit keeps the checksum in the opposite bit order. It turns around what
    // is read from it, but not what is written.
    dma_sniffer_enable(channel, DMA_SNIFF_CTRL_CALC_VALUE_CRC32R, true);
    dma_sniffer_set_output_reverse_enabled(true);
    dma_sniffer_set_output_invert_enabled(true);
    dma_sniffer_set_data_accumulator(reverseBits(~previous));
    dma_channel_configure(channel, &config, &unused, data, size, true);
    dma_channel_wait_for_finish_blocking(channel);
    uint32_t crc = dma_sniffer_get_data_accumulator();
    dma_sniffer_disable(); // Also resets the bit order, for the display
    return crc;
}
