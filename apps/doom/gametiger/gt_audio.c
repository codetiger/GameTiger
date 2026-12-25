// Plays the sound of Doom with the PWM of the console. As in the firmware, each sample is
// spread over several levels, and the rounding error of one is added to the next.

#include "gametiger.h"

#include "hardware/clocks.h"
#include "hardware/dma.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#include "hardware/structs/watchdog.h"
#include "hardware/sync.h"

#include "i_picosound.h"

// From Doom, in stereo. It writes both sides at once, so they are aligned for that.
#define BUFFERS 2
#define BUFFER_SAMPLES 1024
static int16_t __aligned(4) samples[BUFFERS][BUFFER_SAMPLES * 2];
static mem_buffer_t memory[BUFFERS];
static audio_buffer_t buffers[BUFFERS];
static volatile bool isFull[BUFFERS];
static uint8_t writeBuffer;

// To the PWM. See pwmshaper.h of the firmware for the levels.
#define PART_SAMPLES 64
#define LEVELS_PER_SAMPLE 4
#define CYCLES_PER_LEVEL 5 // Of the PWM
#define CENTER (40 << 16)
#define AMPLITUDE 20
#define RISE 100 // Raises the center slowly, as a jump would be a loud pop
static uint16_t levels[2][PART_SAMPLES * LEVELS_PER_SAMPLE];
static uint8_t nextLevels;
static uint dmaChannel;
static int32_t gain;

static void __not_in_flash_func(fillLevels)(uint16_t *to) {
    static uint8_t readBuffer;
    static uint16_t position;
    static int32_t center, last;
    static uint32_t error;
    const int16_t *from = isFull[readBuffer] ? &samples[readBuffer][position * 2] : NULL;
    for (int i = 0; i < PART_SAMPLES; i++) {
        if (center < CENTER)
            center = center + RISE * LEVELS_PER_SAMPLE < CENTER ? center + RISE * LEVELS_PER_SAMPLE : CENTER;
        int32_t next = center;
        if (from != NULL) {
            // Both sides together have twice the range
            next += (((from[0] + from[1]) * gain) >> 8) * AMPLITUDE;
            from += 2;
            if (next < 0)
                next = 0;
        }
        const int32_t change = (next - last) / LEVELS_PER_SAMPLE;
        int32_t value = last;
        for (int j = 0; j < LEVELS_PER_SAMPLE; j++) {
            value += change;
            const uint32_t wanted = value + error;
            *to++ = wanted >> 16;
            error = wanted & 0xffff;
        }
        last = next;
    }
    if (from != NULL) {
        position += PART_SAMPLES;
        if (position == BUFFER_SAMPLES) {
            position = 0;
            __compiler_memory_barrier();
            isFull[readBuffer] = false;
            readBuffer ^= 1;
        }
    }
}

static void __not_in_flash_func(partPlayed)(void) {
    dma_hw->ints0 = 1u << dmaChannel;
    dma_hw->ch[dmaChannel].al3_read_addr_trig = (uintptr_t)levels[nextLevels];
    nextLevels ^= 1;
    fillLevels(levels[nextLevels]);
}

void gt_audio_init(void) {
    for (int i = 0; i < BUFFERS; i++) {
        memory[i].bytes = (uint8_t*)samples[i];
        memory[i].size = sizeof(samples[i]);
        buffers[i].buffer = &memory[i];
        buffers[i].max_sample_count = BUFFER_SAMPLES;
    }
    extern uint32_t gt_volume;
    gain = gt_volume;

    const uint32_t cycles = clock_get_hz(clk_sys) / (PICO_SOUND_SAMPLE_FREQ * LEVELS_PER_SAMPLE);
    const uint32_t wrap = (cycles + CYCLES_PER_LEVEL / 2) / CYCLES_PER_LEVEL;
    const uint slice = pwm_gpio_to_slice_num(AUDIO_PIN);
    pwm_config config = pwm_get_default_config();
    pwm_config_set_wrap(&config, wrap - 1);
    pwm_init(slice, &config, true);
    pwm_set_gpio_level(AUDIO_PIN, 0);
    // The trimmer on the board can connect the pin to ground, so limit the current
    gpio_set_drive_strength(AUDIO_PIN, GPIO_DRIVE_STRENGTH_2MA);
    gpio_set_function(AUDIO_PIN, GPIO_FUNC_PWM);

    const uint timer = dma_claim_unused_timer(true);
    dma_timer_set_fraction(timer, 1, wrap * CYCLES_PER_LEVEL);
    dmaChannel = dma_claim_unused_channel(true);
    dma_channel_config dma = dma_channel_get_default_config(dmaChannel);
    channel_config_set_transfer_data_size(&dma, DMA_SIZE_16);
    channel_config_set_dreq(&dma, dma_get_timer_dreq(timer));
    dma_channel_configure(dmaChannel, &dma, &pwm_hw->slice[slice].cc, NULL, PART_SAMPLES * LEVELS_PER_SAMPLE, false);
    dma_channel_set_irq0_enabled(dmaChannel, true);
    irq_set_exclusive_handler(DMA_IRQ_0, partPlayed);
    irq_set_priority(DMA_IRQ_0, 0x40);
    irq_set_enabled(DMA_IRQ_0, true);
    fillLevels(levels[0]);
    fillLevels(levels[1]);
    nextLevels = 1;
    dma_channel_set_read_addr(dmaChannel, levels[0], true);
}

// Both cores ask for buffers, but the code that fills one must not run twice at a time
static volatile bool isTaken;

audio_buffer_t *gt_audio_take(void) {
    spin_lock_t *lock = spin_lock_instance(PICO_SPINLOCK_ID_OS1);
    const uint32_t state = spin_lock_blocking(lock);
    const bool isFree = !isTaken && !isFull[writeBuffer];
    if (isFree)
        isTaken = true;
    spin_unlock(lock, state);
    return isFree ? &buffers[writeBuffer] : NULL;
}

void gt_audio_give(audio_buffer_t *buffer) {
    __dmb();
    isFull[writeBuffer] = true;
    writeBuffer ^= 1;
    __dmb();
    isTaken = false;
}
