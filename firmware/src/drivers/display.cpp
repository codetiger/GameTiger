#include "drivers/display.h"

#include <stdio.h>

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

    this->rowList[DISPLAY_HEIGHT] = NULL;
    this->selectColumns(0, DISPLAY_WIDTH);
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
    uint8_t buf1[] = {sx >> 8, sx & 0xFF, (ex-1) >> 8, (ex-1) & 0xFF};
    this->sendData(ST7789_CASET, buf1);

    uint8_t buf2[] = {sy >> 8, sy & 0xFF, (ey-1) >> 8, (ey-1) & 0xFF};
    this->sendData(ST7789_RASET, buf2);

    this->sendData(ST7789_RAMWR);
}

void Display::setCursor(const uint16_t x, const uint16_t y) {
    this->setWindow(x, y, x+1, y+1);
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

void Display::selectColumns(uint16_t x, uint16_t width) {
    for (int y = 0; y < DISPLAY_HEIGHT; y++)
        this->rowList[y] = &this->frameBuffer->buffer[y * DISPLAY_WIDTH + x];
    dma_channel_set_trans_count(this->dmaSPIChannel, width, false);
    this->sentX = x;
    this->sentWidth = width;
}

void Display::setActiveColumns(uint16_t x, uint16_t width) {
    this->activeX = x;
    this->activeWidth = width;
    this->framesToFull = 0;
}

void Display::waitForFlush() {
    this->frameBuffer->getRow(DISPLAY_HEIGHT - 1);
    while(spi_is_busy(spi0))
        tight_loop_contents();
}

void Display::update() {
    this->waitForFlush();

    bool full = this->framesToFull == 0;
    this->framesToFull = full ? 60 : this->framesToFull - 1;
    uint16_t x = full ? 0 : this->activeX;
    uint16_t width = full ? DISPLAY_WIDTH : this->activeWidth;

    // Every frame starts with the write command, so that a disturbance on the
    // connection cannot shift the picture for longer than one frame
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    if(x != this->sentX || width != this->sentWidth) {
        this->selectColumns(x, width);
        this->setWindow(x, 0, x + width, DISPLAY_HEIGHT);
    } else
        this->sendData(ST7789_RAMWR);
    spi_set_format(spi0, 16, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_put(DISPLAY_DC_PIN, 1);

    this->frameBuffer->startSend(this->dmaSPIChannel, this->dmaListChannel, this->rowList);
    dma_channel_set_read_addr(this->dmaListChannel, this->rowList, true);
}

Display::~Display() {
}

void Display::clear(Color c) {
    this->frameBuffer->clear(c);
}

void Display::setPixel(Vec2 pos, Color &c, uint8_t alpha) {
    this->frameBuffer->setPixel(pos, c, alpha);
}

void Display::drawBitmapRow(Vec2 pos, int width, Color *c) {
    this->frameBuffer->drawBitmapRow(pos, width, c);
}

void Display::fillRect(Rect2 rect, Color &c, uint8_t alpha) {
    this->frameBuffer->fillRect(rect, c, alpha);
}

void Display::hLine(Vec2 pos, int width, Color &c, uint8_t alpha) {
    this->frameBuffer->hLine(pos, width, c, alpha);
}

void Display::vLine(Vec2 pos, int height, Color &c, uint8_t alpha) {
    this->frameBuffer->vLine(pos, height, c, alpha);
}

void Display::rect(Rect2 rect, Color &c, uint8_t alpha) {
    this->frameBuffer->rect(rect, c, alpha);
}
