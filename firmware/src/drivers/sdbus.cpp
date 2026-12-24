#include "drivers/sdbus.h"

#include "board_config.h"
#include "hardware/clocks.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "pico/time.h"
#include "sdbus.pio.h"

#define SLOW_HZ 400000
// Cards allow 25 MHz. Stay below, as the wires have no series resistors.
#define FAST_HZ 17000000
#define CYCLES_PER_BIT 4

static const PIO pio = pio0;
static int stateMachine = -1;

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
    }
    setSpeed(SLOW_HZ);
}

void sdBusSetFast() {
    setSpeed(FAST_HZ);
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

uint32_t sdBusTimeMS() {
    return to_ms_since_boot(get_absolute_time());
}
