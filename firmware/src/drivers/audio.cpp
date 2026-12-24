#include "drivers/audio.h"

#include <stdio.h>

#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"

#include "board_config.h"
#include "drivers/pwmshaper.h"
#include "engine/sound.h"

// The PWM runs at about 1 MHz, far above what the amplifier passes on
#define PWM_LEVELS 256
#define BUFFER_SAMPLES 128

// These fill the 4 KB of memory that are meant for the stack of the second core,
// which is not used
static uint16_t __scratch_x("audio") buffers[2][BUFFER_SAMPLES * PwmShaper::LEVELS_PER_SAMPLE];
static uint8_t nextBuffer;
static uint dmaChannel;
static PwmShaper shaper;

static void __not_in_flash_func(fillBuffer)(uint16_t *buffer) {
    static int16_t samples[BUFFER_SAMPLES]; // Too large for the stack
    mixSound(samples, BUFFER_SAMPLES);
    shaper.convert(samples, buffer, BUFFER_SAMPLES);
}

// One buffer has been played: start the other one at once, and then fill this one
// again. If the interrupt is late, as while writing to the flash, the last level
// stays, which is silent.
static void __not_in_flash_func(audioHandler)() {
    dma_hw->ints0 = 1u << dmaChannel;
    dma_hw->ch[dmaChannel].al3_read_addr_trig = (uintptr_t)buffers[nextBuffer];
    nextBuffer ^= 1;
    fillBuffer(buffers[nextBuffer]);
}

void initAudio() {
    printf("[Audio] driver loading...\n");
    uint slice = pwm_gpio_to_slice_num(AUDIO_PIN);
    pwm_config config = pwm_get_default_config();
    pwm_config_set_wrap(&config, PWM_LEVELS - 1);
    pwm_init(slice, &config, true);
    pwm_set_gpio_level(AUDIO_PIN, 0);
    // The trimmer on the board can connect the pin to ground, so limit the current
    gpio_set_drive_strength(AUDIO_PIN, GPIO_DRIVE_STRENGTH_2MA);
    gpio_set_function(AUDIO_PIN, GPIO_FUNC_PWM);

    // Send a new level every few PWM cycles
    uint32_t cycles = clock_get_hz(clk_sys) / (SAMPLE_RATE * PwmShaper::LEVELS_PER_SAMPLE);
    cycles = (cycles + PWM_LEVELS / 2) / PWM_LEVELS * PWM_LEVELS;
    uint timer = dma_claim_unused_timer(true);
    dma_timer_set_fraction(timer, 1, cycles);

    dmaChannel = dma_claim_unused_channel(true);
    dma_channel_config dma = dma_channel_get_default_config(dmaChannel);
    // A 16 bit write sets both channels of the slice, but only one has a pin
    channel_config_set_transfer_data_size(&dma, DMA_SIZE_16);
    channel_config_set_read_increment(&dma, true);
    channel_config_set_write_increment(&dma, false);
    channel_config_set_dreq(&dma, dma_get_timer_dreq(timer));
    dma_channel_configure(dmaChannel, &dma, &pwm_hw->slice[slice].cc, NULL, BUFFER_SAMPLES * PwmShaper::LEVELS_PER_SAMPLE, false);

    dma_channel_set_irq0_enabled(dmaChannel, true);
    irq_set_exclusive_handler(DMA_IRQ_0, audioHandler);
    irq_set_enabled(DMA_IRQ_0, true);
    fillBuffer(buffers[0]);
    fillBuffer(buffers[1]);
    nextBuffer = 1;
    dma_channel_set_read_addr(dmaChannel, buffers[0], true);
    printf("[Audio] Done, %lu samples per second\n", (unsigned long)(clock_get_hz(clk_sys) / cycles / PwmShaper::LEVELS_PER_SAMPLE));
}
