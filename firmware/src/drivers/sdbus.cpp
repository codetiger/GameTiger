#include "drivers/sdbus.h"

#include <stdlib.h>

#include "board_config.h"
#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "pico/time.h"
#include "sdbus.pio.h"

#define START_HZ 400000
// In the order of SdBusSpeed. With a system clock of 266 MHz, these are 16.6, 22.2 and 33.3 MHz.
// Cards allow 25 MHz, and 50 MHz in their high speed mode.
static const uint32_t speeds[] = {17000000, 25000000, 34000000};
#define CYCLES_PER_BIT 4

static const PIO pio = pio0;
static int stateMachine = -1;
static uint sendChannel, receiveChannel, copyChannel;
static uint8_t ones = 0xff; // Sent while receiving

// The buffer of a stream. The DMA needs its start to be a multiple of its size.
#define STREAM_BITS 13
#define STREAM_SIZE (1u << STREAM_BITS)
static uint8_t *streamMemory, *stream;
static uint32_t streamSent, streamTaken; // Bytes since it was opened

static void setSpeed(uint32_t hz) {
    // Round up, so that it is never faster than asked for
    uint32_t bitClock = hz * CYCLES_PER_BIT;
    uint32_t divider = (clock_get_hz(clk_sys) + bitClock - 1) / bitClock;
    pio_sm_set_clkdiv_int_frac(pio, stateMachine, divider, 0);
}

void sdBusInit() {
    if(stateMachine < 0) {
        stateMachine = pio_claim_unused_sm(pio, true);
        uint offset = pio_add_program(pio, &sdbus_program);

        gpio_init(SD_CS_PIN);
        gpio_put(SD_CS_PIN, 1);
        gpio_set_dir(SD_CS_PIN, GPIO_OUT);

        pio_sm_config config = sdbus_program_get_default_config(offset);
        sm_config_set_out_pins(&config, SD_MOSI_PIN, 1);
        sm_config_set_in_pins(&config, SD_MISO_PIN);
        sm_config_set_sideset_pins(&config, SD_CLK_PIN);
        sm_config_set_out_shift(&config, false, true, 8);
        sm_config_set_in_shift(&config, false, true, 8);

        uint32_t outputs = 1u << SD_CLK_PIN | 1u << SD_MOSI_PIN;
        pio_sm_set_pins_with_mask(pio, stateMachine, 1u << SD_MOSI_PIN, outputs);
        pio_sm_set_pindirs_with_mask(pio, stateMachine, outputs, outputs | 1u << SD_MISO_PIN);
        pio_gpio_init(pio, SD_CLK_PIN);
        pio_gpio_init(pio, SD_MOSI_PIN);
        pio_gpio_init(pio, SD_MISO_PIN);
        gpio_pull_up(SD_MISO_PIN); // The board has no resistor for this
        // Its delay of two cycles would make the timing tighter
        hw_set_bits(&pio->input_sync_bypass, 1u << SD_MISO_PIN);

        pio_sm_init(pio, stateMachine, offset, &config);
        pio_sm_set_enabled(pio, stateMachine, true);
        sendChannel = dma_claim_unused_channel(true);
        receiveChannel = dma_claim_unused_channel(true);
        copyChannel = dma_claim_unused_channel(true);
    }
    setSpeed(START_HZ);
}

void sdBusSetSpeed(SdBusSpeed speed) {
    setSpeed(speeds[speed]);
}

void sdBusSelect(bool selected) {
    gpio_put(SD_CS_PIN, !selected);
}

void sdBusTransfer(const uint8_t *out, uint8_t *in, size_t size) {
    // Bytes use the highest bits of the register. A write of 8 bits fills all of it.
    io_rw_8 *sendRegister = (io_rw_8*)&pio->txf[stateMachine];
    size_t sent = 0, received = 0;
    while(received < size) {
        // Never have more bytes under way than fit into the receive queue
        if(sent < size && sent - received < 4) {
            *sendRegister = out != NULL ? out[sent] : 0xff;
            sent++;
        }
        if(!pio_sm_is_rx_fifo_empty(pio, stateMachine)) {
            uint8_t value = pio_sm_get(pio, stateMachine);
            if(in != NULL)
                in[received] = value;
            received++;
        }
    }
}

static void startChannel(uint channel, bool isSending, volatile void *to, const volatile void *from, bool toMemory, bool fromMemory, size_t size) {
    dma_channel_config config = dma_channel_get_default_config(channel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_8);
    channel_config_set_read_increment(&config, fromMemory);
    channel_config_set_write_increment(&config, toMemory);
    channel_config_set_dreq(&config, pio_get_dreq(pio, stateMachine, isSending));
    channel_config_set_sniff_enable(&config, true); // Only used for the selected channel
    dma_channel_configure(channel, &config, to, from, size, true);
}

// Calculates the CRC16 of what a channel transfers. USB storage uses this in an
// interrupt, while the display may be using the checksum unit. So this lets its
// transfer finish, and puts everything back at the end.
class BlockChecksum {
private:
    uint32_t oldControl, oldData;
public:
    BlockChecksum(uint channel) : oldControl(dma_hw->sniff_ctrl) {
        if(this->oldControl & DMA_SNIFF_CTRL_EN_BITS)
            dma_channel_wait_for_finish_blocking((this->oldControl & DMA_SNIFF_CTRL_DMACH_BITS) >> DMA_SNIFF_CTRL_DMACH_LSB);
        dma_hw->sniff_ctrl = 0; // The checksum is read as it is stored
        this->oldData = dma_hw->sniff_data;
        dma_sniffer_enable(channel, DMA_SNIFF_CTRL_CALC_VALUE_CRC16, false);
        dma_sniffer_set_data_accumulator(0);
    }
    ~BlockChecksum() {
        dma_hw->sniff_data = this->oldData;
        dma_hw->sniff_ctrl = this->oldControl;
    }
    uint16_t get() { return dma_sniffer_get_data_accumulator(); }
};

// One of out and in is NULL
static uint16_t transferBlock(const uint8_t *out, uint8_t *in, size_t size) {
    static uint8_t unused;
    BlockChecksum checksum(out != NULL ? sendChannel : receiveChannel);
    startChannel(receiveChannel, false, in != NULL ? in : &unused, &pio->rxf[stateMachine], in != NULL, false, size);
    startChannel(sendChannel, true, &pio->txf[stateMachine], out != NULL ? out : &ones, false, out != NULL, size);
    dma_channel_wait_for_finish_blocking(receiveChannel);
    return checksum.get();
}

uint16_t sdBusSendBlock(const uint8_t *out, size_t size) {
    return transferBlock(out, NULL, size);
}

uint16_t sdBusReceiveBlock(uint8_t *in, size_t size) {
    return transferBlock(NULL, in, size);
}

void sdBusAllocateStream() {
    streamMemory = (uint8_t*)malloc(2 * STREAM_SIZE);
    stream = (uint8_t*)(((uintptr_t)streamMemory + STREAM_SIZE - 1) & ~(uintptr_t)(STREAM_SIZE - 1));
}

void sdBusFreeStream() {
    free(streamMemory);
    streamMemory = stream = NULL;
}

// The card only sends while it gets a clock, so this never asks for more than fits.
// One byte stays free, as a full buffer would look like an empty one.
static void fillStream() {
    uint32_t space = STREAM_SIZE - 1 - (streamSent - streamTaken);
    if(space < 512 || dma_channel_is_busy(sendChannel))
        return;
    streamSent += space;
    startChannel(sendChannel, true, &pio->txf[stateMachine], &ones, false, false, space);
}

static void waitForStream(size_t size) {
    while(((dma_hw->ch[receiveChannel].write_addr - (uintptr_t)stream - streamTaken) & (STREAM_SIZE - 1)) < size)
        fillStream();
}

void sdBusOpenStream() {
    streamSent = streamTaken = 0;
    dma_channel_config config = dma_channel_get_default_config(receiveChannel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_8);
    channel_config_set_read_increment(&config, false);
    channel_config_set_write_increment(&config, true);
    channel_config_set_ring(&config, true, STREAM_BITS);
    channel_config_set_dreq(&config, pio_get_dreq(pio, stateMachine, false));
    dma_channel_configure(receiveChannel, &config, stream, &pio->rxf[stateMachine], UINT32_MAX, true);
    fillStream();
}

void sdBusCloseStream() {
    dma_channel_abort(sendChannel);
    // Finish the bytes that are under way
    const uint32_t stalled = 1u << (PIO_FDEBUG_TXSTALL_LSB + stateMachine);
    pio->fdebug = stalled;
    while(!(pio->fdebug & stalled) || !pio_sm_is_rx_fifo_empty(pio, stateMachine))
        tight_loop_contents();
    dma_channel_abort(receiveChannel);
}

uint8_t sdBusStreamByte() {
    waitForStream(1);
    return *(volatile uint8_t*)&stream[streamTaken++ % STREAM_SIZE];
}

uint16_t sdBusStreamBlock(uint8_t *in, size_t size) {
    waitForStream(size);
    BlockChecksum checksum(copyChannel);
    dma_channel_config config = dma_channel_get_default_config(copyChannel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_8);
    channel_config_set_read_increment(&config, true);
    channel_config_set_write_increment(&config, true);
    channel_config_set_ring(&config, false, STREAM_BITS); // Goes on at the start of the buffer
    channel_config_set_sniff_enable(&config, true);
    dma_channel_configure(copyChannel, &config, in, &stream[streamTaken % STREAM_SIZE], size, true);
    dma_channel_wait_for_finish_blocking(copyChannel);
    streamTaken += size;
    fillStream();
    return checksum.get();
}

uint32_t sdBusTimeMS() {
    return to_ms_since_boot(get_absolute_time());
}
