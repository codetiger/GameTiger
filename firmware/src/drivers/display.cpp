#include "drivers/display.h"

#include <stdio.h>
#include <algorithm>

#include "hardware/gpio.h"
#include "hardware/spi.h"
#include "pico/time.h"

#include "board_config.h"
#include "engine/common.h"

Display::Display() {
    printf("[Display] driver loading...\n");
    this->frameBuffer = new FrameBuffer(DISPLAY_WIDTH, DISPLAY_HEIGHT);
    this->initHardware();
    printf("[Display] Done\n");
}

void Display::initHardware() {
    gpio_init(DISPLAY_CS_PIN);
    gpio_set_dir(DISPLAY_CS_PIN, GPIO_OUT);

    gpio_init(DISPLAY_RST_PIN);
    gpio_set_dir(DISPLAY_RST_PIN, GPIO_OUT);

    gpio_init(DISPLAY_DC_PIN);
    gpio_set_dir(DISPLAY_DC_PIN, GPIO_OUT);

    spi_init(spi0, 110 * 1000 * 1000); //62.5
    // In mode 3 there is no gap between pixels, unlike in mode 0
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    uint br = spi_get_baudrate(spi0);
    printf("[Display] baudrate: %d\n", br);

    gpio_set_function(DISPLAY_SCK_PIN, GPIO_FUNC_SPI);
    gpio_set_function(DISPLAY_MOSI_PIN, GPIO_FUNC_SPI);
}

void Display::initDMAChannel() { 
    this->dmaSPIChannel = dma_claim_unused_channel(true);
    this->dmaListChannel = dma_claim_unused_channel(true);

    dma_channel_config config = dma_channel_get_default_config(this->dmaSPIChannel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_16);
    channel_config_set_read_increment(&config, true);
    channel_config_set_write_increment(&config, false);
    channel_config_set_dreq(&config, DREQ_SPI0_TX);
    channel_config_set_chain_to(&config, this->dmaListChannel);
    dma_channel_configure(this->dmaSPIChannel, &config, &spi_get_hw(spi0)->dr, NULL, DISPLAY_WIDTH, false);

    config = dma_channel_get_default_config(this->dmaListChannel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_32);
    channel_config_set_read_increment(&config, true);
    channel_config_set_write_increment(&config, false);
    dma_channel_configure(this->dmaListChannel, &config, &dma_hw->ch[this->dmaSPIChannel].al3_read_addr_trig, this->rowList, 1, false);

    dma_channel_set_irq1_enabled(this->dmaSPIChannel, true);

    this->dmaSumChannel = dma_claim_unused_channel(true);
    config = dma_channel_get_default_config(this->dmaSumChannel);
    channel_config_set_transfer_data_size(&config, DMA_SIZE_32);
    channel_config_set_read_increment(&config, true);
    channel_config_set_write_increment(&config, false);
    channel_config_set_sniff_enable(&config, true);
    static uint32_t unused;
    dma_channel_configure(this->dmaSumChannel, &config, &unused, NULL, DISPLAY_WIDTH / 2, false);
}

void Display::initSequence() {
    this->reset();
    gpio_put(DISPLAY_CS_PIN, 0);
    
    this->sendData(ST7789_SLPOUT);

    this->sendData(ST7789_MADCTL, (uint8_t)0x78);  //0xB8 or 0x78 rotation
    this->sendData(ST7789_COLMOD, 0x55);

    uint8_t buf4[] = {0x0C, 0x0C, 0x00, 0x33, 0x33};
    this->sendData(ST7789_PORCTRL, buf4);
    this->sendData(ST7789_GCTRL, 0x75);
    this->sendData(ST7789_VCOMS, 0x2B);
    this->sendData(ST7789_LCMCTRL, 0x2C);

    this->sendData(ST7789_VDVVRHEN, 0x01);
    this->sendData(ST7789_VRHS, 0x0B);
    this->sendData(ST7789_VDVSET, 0x20);
    this->sendData(ST7789_FRCTR2, 0x0F);

    uint8_t buf6[] = {0xA4, 0xA1};
    this->sendData(ST7789_PWCTRL1, buf6);
                 
    uint8_t buf7[] = {0xD0, 0x01, 0x04, 0x09, 0x0B, 0x07, 0x2E, 0x44, 0x43, 0x0B, 0x16, 0x15, 0x17, 0x1D};
    this->sendData(ST7789_PVGAMCTRL, buf7);

    uint8_t buf8[] = {0xD0, 0x01, 0x05, 0x0A, 0x0B, 0x08, 0x2F, 0x44, 0x41, 0x0A, 0x15, 0x14, 0x19, 0x1D};
    this->sendData(ST7789_NVGAMCTRL, buf8);

    this->sendData(ST7789_DISPON);

    this->setWindow(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);
}

void Display::reset() {
    gpio_put(DISPLAY_CS_PIN, 1);
    
    gpio_put(DISPLAY_RST_PIN, 1);
    sleep_ms(10);
    gpio_put(DISPLAY_RST_PIN, 0);
    sleep_ms(10);
    gpio_put(DISPLAY_RST_PIN, 1);
    sleep_ms(120);
}

void Display::setWindow(const uint16_t sx, const uint16_t sy, const uint16_t ex, const uint16_t ey){
    // The controller wants the last column and row, high byte first
    const uint16_t lastX = ex - 1, lastY = ey - 1;
    uint8_t buf1[] = {(uint8_t)(sx >> 8), (uint8_t)sx, (uint8_t)(lastX >> 8), (uint8_t)lastX};
    this->sendData(ST7789_CASET, buf1);

    uint8_t buf2[] = {(uint8_t)(sy >> 8), (uint8_t)sy, (uint8_t)(lastY >> 8), (uint8_t)lastY};
    this->sendData(ST7789_RASET, buf2);

    this->sendData(ST7789_RAMWR);
}

void Display::sendData(const uint8_t cmd, const uint8_t data) {
    this->write_cmd(cmd);
    this->write_data(data);
}

void Display::sendData(const uint8_t cmd) {
    this->write_cmd(cmd);
}

void Display::write_cmd(const uint8_t cmd) {
    gpio_put(DISPLAY_DC_PIN, 0);
    uint8_t buf[] = {cmd};
    spi_write_blocking(spi0, buf, 1);
}

void Display::write_data(const uint8_t data) {
    gpio_put(DISPLAY_DC_PIN, 1);
    uint8_t buf[] = {data};
    spi_write_blocking(spi0, buf, 1);
}

void Display::write_data(const uint8_t *data, size_t length) {
    gpio_put(DISPLAY_DC_PIN, 1);
    spi_write_blocking(spi0, data, length);
}

void Display::setActiveColumns(uint16_t x, uint16_t width) {
    this->activeX = x;
    this->activeWidth = width;
    this->framesToFull = 0;
}

void Display::waitForFlush() {
    this->frameBuffer->waitForAll();
    while(spi_is_busy(spi0))
        tight_loop_contents();
}

// Compares the rows with the ones sent before, using the checksum unit of the DMA
bool __not_in_flash_func(Display::findChangedRows)(int &top, int &bottom) {
    dma_channel_hw_t *dma = &dma_hw->ch[this->dmaSumChannel];
    top = DISPLAY_HEIGHT;
    bottom = -1;

    dma_sniffer_enable(this->dmaSumChannel, DMA_SNIFF_CTRL_CALC_VALUE_CRC32, true);
    for (int y = 0; y < DISPLAY_HEIGHT; y++) {
        dma_hw->sniff_data = 0xffffffff;
        dma->al3_read_addr_trig = (uintptr_t)&this->frameBuffer->buffer[y * DISPLAY_WIDTH];
        while(dma->ctrl_trig & DMA_CH0_CTRL_TRIG_BUSY_BITS)
            tight_loop_contents();

        uint32_t sum = dma_hw->sniff_data;
        if(sum != this->rowSums[y]) {
            this->rowSums[y] = sum;
            top = std::min(top, y);
            bottom = y;
        }
    }
    dma_sniffer_disable();
    return bottom >= top;
}

void Display::update() {
    this->waitForFlush();

    int top, bottom;
    uint16_t x = this->activeX, width = this->activeWidth;
    bool changed = this->findChangedRows(top, bottom);
    if(this->framesToFull == 0) {
        this->framesToFull = 60;
        top = 0;
        bottom = DISPLAY_HEIGHT - 1;
        x = 0;
        width = DISPLAY_WIDTH;
    } else {
        this->framesToFull--;
        if(!changed)
            return;
    }

    for (int y = top; y <= bottom; y++)
        this->rowList[y] = &this->frameBuffer->buffer[y * DISPLAY_WIDTH + x];
    this->rowList[bottom + 1] = NULL;
    dma_channel_set_trans_count(this->dmaSPIChannel, width, false);

    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    this->setWindow(x, top, x + width, bottom + 1);
    spi_set_format(spi0, 16, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_put(DISPLAY_DC_PIN, 1);

    this->frameBuffer->startSend(this->dmaSPIChannel, this->dmaListChannel, &this->rowList[top], top, bottom);
    dma_channel_set_read_addr(this->dmaListChannel, &this->rowList[top], true);
}

Display::~Display() {
}

void Display::clear(Color c) {
    this->frameBuffer->clear(c);
}

void Display::setPixel(Vec2 pos, const Color &c, uint8_t alpha) {
    this->frameBuffer->setPixel(pos, c, alpha);
}

void Display::drawBitmapRow(Vec2 pos, int width, const Color *c) {
    this->frameBuffer->drawBitmapRow(pos, width, c);
}

void Display::fillRect(Rect2 rect, const Color &c, uint8_t alpha) {
    this->frameBuffer->fillRect(rect, c, alpha);
}

void Display::hLine(Vec2 pos, int width, const Color &c, uint8_t alpha) {
    this->frameBuffer->hLine(pos, width, c, alpha);
}

void Display::vLine(Vec2 pos, int height, const Color &c, uint8_t alpha) {
    this->frameBuffer->vLine(pos, height, c, alpha);
}

void Display::rect(Rect2 rect, const Color &c, uint8_t alpha) {
    this->frameBuffer->rect(rect, c, alpha);
}
