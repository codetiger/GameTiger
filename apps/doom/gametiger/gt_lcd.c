// Sends the picture to the display of the GameTiger console (ST7789), line by line. Doom
// has 200 lines for a screen of 4:3, so every fifth one is shown twice.
//
// This runs on the second core while the first one can be writing to the flash, so all
// of it is in the RAM.

#include "gametiger.h"

#include "hardware/dma.h"
#include "hardware/exception.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/spi.h"
#include "hardware/structs/systick.h"
#include "hardware/clocks.h"
#include "hardware/sync.h"
#include "pico/time.h"

#define WIDTH 320
#define LINES 200
#define BUFFERS 4

static uint32_t buffers[BUFFERS][WIDTH / 2];
static volatile uint8_t head, tail; // Count up. Buffers from tail to head are full.
static volatile bool isSending, isSecondTime, isIdle;
static int nextLine;
static int8_t bufferLine[BUFFERS]; // Of a line: line % 5
static uint dmaChannel;

static void command(uint8_t code, const uint8_t *data, int length) {
    gpio_put(DISPLAY_DC_PIN, 0);
    spi_write_blocking(spi0, &code, 1);
    gpio_put(DISPLAY_DC_PIN, 1);
    if (length > 0)
        spi_write_blocking(spi0, data, length);
}

// The same settings as in display.cpp of the console
void gt_lcd_init(void) {
    static const uint8_t pins[] = {DISPLAY_CS_PIN, DISPLAY_RST_PIN, DISPLAY_DC_PIN};
    for (int i = 0; i < 3; i++) {
        gpio_init(pins[i]);
        gpio_set_dir(pins[i], GPIO_OUT);
    }
    spi_init(spi0, 110 * 1000 * 1000);
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_set_function(DISPLAY_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(DISPLAY_MOSI_PIN, GPIO_FUNC_SPI);

    gpio_put(DISPLAY_CS_PIN, 1);
    gpio_put(DISPLAY_RST_PIN, 1);
    busy_wait_ms(10);
    gpio_put(DISPLAY_RST_PIN, 0);
    busy_wait_ms(10);
    gpio_put(DISPLAY_RST_PIN, 1);
    busy_wait_ms(120);
    gpio_put(DISPLAY_CS_PIN, 0);

    // Each line: the command, how many bytes follow, and these
    static const uint8_t sequence[] = {
        0x11, 0, // Wake up
        0x36, 1, 0x78, // Rotation
        0x3a, 1, 0x55, // 16 bits for each pixel
        0xb2, 5, 0x0c, 0x0c, 0x00, 0x33, 0x33,
        0xb7, 1, 0x75, 0xbb, 1, 0x2b, 0xc0, 1, 0x2c, 0xc2, 1, 0x01, 0xc3, 1, 0x0b, 0xc4, 1, 0x20, 0xc6, 1, 0x0f,
        0xd0, 2, 0xa4, 0xa1,
        0xe0, 14, 0xd0, 0x01, 0x04, 0x09, 0x0b, 0x07, 0x2e, 0x44, 0x43, 0x0b, 0x16, 0x15, 0x17, 0x1d,
        0xe1, 14, 0xd0, 0x01, 0x05, 0x0a, 0x0b, 0x08, 0x2f, 0x44, 0x41, 0x0a, 0x15, 0x14, 0x19, 0x1d,
        0x2a, 4, 0, 0, (WIDTH - 1) >> 8, (WIDTH - 1) & 0xff,
        0x2b, 4, 0, 0, 0, 239,
        0x2c, 0,
    };
    for (unsigned i = 0; i < sizeof(sequence); i += 2 + sequence[i + 1])
        command(sequence[i], &sequence[i + 2], sequence[i + 1]);
    // Black, until the first picture
    for (int i = 0; i < WIDTH * 240; i++) {
        static const uint8_t black[2];
        spi_write_blocking(spi0, black, 2);
    }
    static const uint8_t on = 0x29;
    command(on, NULL, 0);

    dmaChannel = dma_claim_unused_channel(true);
    dma_channel_config config = dma_channel_get_default_config(dmaChannel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_16);
    channel_config_set_dreq(&config, DREQ_SPI0_TX);
    dma_channel_configure(dmaChannel, &config, &spi_get_hw(spi0)->dr, NULL, WIDTH, false);
    dma_channel_set_irq1_enabled(dmaChannel, true);
    isIdle = true;
}

static __force_inline void requestLines(void) {
    *(io_rw_32*)(PPB_BASE + M0PLUS_NVIC_ISPR_OFFSET) = 1u << GT_FILL_IRQ;
}

static __force_inline void send(void) {
    isSending = true;
    dma_hw->ch[dmaChannel].al3_read_addr_trig = (uintptr_t)buffers[tail % BUFFERS];
}

static void __not_in_flash_func(lineSent)(void) {
    dma_hw->ints1 = 1u << dmaChannel;
    if (bufferLine[tail % BUFFERS] == 4 && !isSecondTime) {
        isSecondTime = true;
        send();
        return;
    }
    isSecondTime = false;
    tail = tail + 1;
    if (tail != head)
        send();
    else
        isSending = false;
    requestLines();
}

// Looks for a new picture every millisecond
static void __not_in_flash_func(tick)(void) {
    if (isIdle && gt_lcd_is_frame_needed()) {
        isIdle = false;
        requestLines();
    }
}

void gt_lcd_start_core1(void) {
    irq_set_exclusive_handler(DMA_IRQ_1, lineSent);
    irq_set_priority(DMA_IRQ_1, 0);
    irq_set_enabled(DMA_IRQ_1, true);
    exception_set_exclusive_handler(SYSTICK_EXCEPTION, tick);
    systick_hw->rvr = clock_get_hz(clk_sys) / 1000 - 1;
    systick_hw->cvr = 0;
    systick_hw->csr = 7;
}

uint32_t *__not_in_flash_func(gt_lcd_begin_line)(int *line) {
    if (isIdle || (uint8_t)(head - tail) == BUFFERS)
        return NULL;
    if (nextLine == 0) {
        if (isSending) // The interrupt comes again after the last line
            return NULL;
        if (!gt_lcd_is_frame_needed()) {
            isIdle = true;
            return NULL;
        }
        // Start at the top. Each command also repairs a picture that has moved.
        while (spi_is_busy(spi0))
            tight_loop_contents();
        gpio_put(DISPLAY_DC_PIN, 0);
        spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
        spi_get_hw(spi0)->dr = 0x2c;
        while (spi_is_busy(spi0))
            tight_loop_contents();
        spi_set_format(spi0, 16, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
        gpio_put(DISPLAY_DC_PIN, 1);
    }
    *line = nextLine;
    return buffers[head % BUFFERS];
}

void __not_in_flash_func(gt_lcd_end_line)(void) {
    int part = nextLine;
    while (part >= 5)
        part -= 5;
    bufferLine[head % BUFFERS] = part;
    nextLine = nextLine + 1 == LINES ? 0 : nextLine + 1;
    uint32_t state = save_and_disable_interrupts();
    head = head + 1;
    if (!isSending)
        send();
    restore_interrupts(state);
}
