#include "drivers/display.h"

#include <stdio.h>
#include <algorithm>

#include "displaypicture.pio.h"
#include "hardware/gpio.h"
#include "hardware/pio.h"
#include "hardware/spi.h"
#include "pico/time.h"

#include "board_config.h"
#include "engine/common.h"

static const PIO picturePio = pio1;

// Height of the corner next to a picture, which holds the battery icon
#define CORNER_HEIGHT 24

// All rows are sent again after this many frames
#define FRAMES_TO_FULL 60
// Rows of the screen around a picture that are sent in each of these frames
#define MARGIN_ROWS (DISPLAY_HEIGHT / FRAMES_TO_FULL)
static_assert(DISPLAY_HEIGHT % FRAMES_TO_FULL == 0, "Some rows would never be sent");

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
    this->initPicturePio();
}

void Display::initPicturePio() {
    this->pictureMachine = pio_claim_unused_sm(picturePio, true);
    uint offset = pio_add_program(picturePio, &displaypicture_program);
    pio_sm_config config = displaypicture_program_get_default_config(offset);
    sm_config_set_out_pins(&config, DISPLAY_MOSI_PIN, 1);
    sm_config_set_sideset_pins(&config, DISPLAY_SCK_PIN);
    sm_config_set_out_shift(&config, false, true, 32);
    sm_config_set_fifo_join(&config, PIO_FIFO_JOIN_TX);
    const uint32_t pins = 1u << DISPLAY_SCK_PIN | 1u << DISPLAY_MOSI_PIN;
    pio_sm_set_pins_with_mask(picturePio, this->pictureMachine, pins, pins);
    pio_sm_set_pindirs_with_mask(picturePio, this->pictureMachine, pins, pins);
    pio_sm_init(picturePio, this->pictureMachine, offset, &config);
    pio_sm_set_enabled(picturePio, this->pictureMachine, true);
}

// Both keep the clock high while they wait, so the display sees no change
void Display::givePinsToPio(bool toPio) {
    if(toPio == this->pioHasPins)
        return;
    if(!toPio) {
        // The program only waits for data once it has sent everything
        const uint32_t stalled = 1u << (PIO_FDEBUG_TXSTALL_LSB + this->pictureMachine);
        picturePio->fdebug = stalled;
        while(!(picturePio->fdebug & stalled))
            tight_loop_contents();
    }
    gpio_set_function(DISPLAY_SCK_PIN, toPio ? GPIO_FUNC_PIO1 : GPIO_FUNC_SPI);
    gpio_set_function(DISPLAY_MOSI_PIN, toPio ? GPIO_FUNC_PIO1 : GPIO_FUNC_SPI);
    this->pioHasPins = toPio;
}

void Display::setPixelTarget(volatile void *address, uint dreq, uint32_t rowPixels) {
    dma_channel_config config = dma_get_channel_config(this->dmaSPIChannel);
    channel_config_set_dreq(&config, dreq);
    dma_channel_configure(this->dmaSPIChannel, &config, address, NULL, rowPixels, false);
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

uint8_t *Display::startPicture(const PictureFormat &format, size_t *freeSize) {
    // Show a black screen first, as the area around the picture is not stored
    this->endPicture();
    this->update();
    this->waitForFlush();

    this->pictureX = format.x;
    this->pictureWidth = format.width;
    this->picturePadding = format.padding;
    this->isStretched = format.isStretched;
    if(this->isStretched)
        this->setPixelTarget(&picturePio->txf[this->pictureMachine], pio_get_dreq(picturePio, this->pictureMachine, true), format.pixels);
    else
        this->setPixelTarget(&spi_get_hw(spi0)->dr, DREQ_SPI0_TX, format.pixels);
    uint8_t *memory = this->frameBuffer->startPicture(format.pixels, format.lines, {format.x + format.width, 0, DISPLAY_WIDTH, CORNER_HEIGHT}, freeSize);
    dma_channel_set_trans_count(this->dmaSumChannel, this->frameBuffer->getLineStride() / 2, false);
    this->framesToFull = 0;
    return memory;
}

void Display::endPicture() {
    this->waitForFlush();
    this->pictureX = 0;
    this->pictureWidth = DISPLAY_WIDTH;
    this->isStretched = false;
    this->setPixelTarget(&spi_get_hw(spi0)->dr, DREQ_SPI0_TX, DISPLAY_WIDTH);
    this->frameBuffer->endPicture();
    dma_channel_set_trans_count(this->dmaSumChannel, this->frameBuffer->getLineStride() / 2, false);
    this->framesToFull = 0;
}

void Display::waitForFlush() {
    this->frameBuffer->waitForAll();
    this->givePinsToPio(false);
    while(spi_is_busy(spi0))
        tight_loop_contents();
}

// Compares the lines with the ones sent before, using the checksum unit of the DMA
bool __not_in_flash_func(Display::findChangedLines)(int &top, int &bottom) {
    dma_channel_hw_t *dma = &dma_hw->ch[this->dmaSumChannel];
    int lines = this->frameBuffer->getLineCount();
    top = lines;
    bottom = -1;

    dma_sniffer_enable(this->dmaSumChannel, DMA_SNIFF_CTRL_CALC_VALUE_CRC32, true);
    for (int line = 0; line < lines; line++) {
        dma_hw->sniff_data = 0xffffffff;
        dma->al3_read_addr_trig = (uintptr_t)this->frameBuffer->getSentLine(line);
        while(dma->ctrl_trig & DMA_CH0_CTRL_TRIG_BUSY_BITS)
            tight_loop_contents();

        uint32_t sum = dma_hw->sniff_data;
        if(sum != this->lineSums[line]) {
            this->lineSums[line] = sum;
            top = std::min(top, line);
            bottom = line;
        }
    }
    dma_sniffer_disable();
    return bottom >= top;
}

// Everything sent after this are the pixels of the given part of the screen
void Display::startPixels(uint16_t x, uint16_t y, uint16_t endX, uint16_t endY) {
    spi_set_format(spi0, 8, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    this->setWindow(x, y, endX, endY);
    spi_set_format(spi0, 16, SPI_CPOL_1, SPI_CPHA_1, SPI_MSB_FIRST);
    gpio_put(DISPLAY_DC_PIN, 1);
}

void Display::sendBlack(uint16_t x, uint16_t y, uint16_t endX, uint16_t endY) {
    static const uint16_t black[64] = {};
    this->startPixels(x, y, endX, endY);
    for (int left = (endX - x) * (endY - y); left > 0; left -= 64)
        spi_write16_blocking(spi0, black, std::min(left, 64));
}

// The screen around a picture is black, except for the corner
void Display::sendMargins(uint16_t y, uint16_t endY) {
    const uint16_t right = this->pictureX + this->pictureWidth;
    if(this->pictureX > 0)
        this->sendBlack(0, y, this->pictureX, endY);
    y = std::max(y, (uint16_t)CORNER_HEIGHT);
    if(y < endY)
        this->sendBlack(right, y, DISPLAY_WIDTH, endY);
}

void Display::sendCorner(bool always) {
    const Area &area = this->frameBuffer->getArea();
    const Color *pixels = this->frameBuffer->getRow(area.top) + area.left;
    const int count = (area.right - area.left) * (area.bottom - area.top);
    uint32_t sum = 0;
    for (int i = 0; i < count; i++)
        sum = sum * 31 + pixels[i].value;
    if(sum == this->cornerSum && !always)
        return;
    this->cornerSum = sum;
    this->startPixels(area.left, area.top, area.right, area.bottom);
    spi_write16_blocking(spi0, (const uint16_t*)pixels, count);
}

void Display::update() {
    this->waitForFlush();

    int top, bottom;
    bool changed = this->findChangedLines(top, bottom);
    bool full = this->framesToFull == 0;
    if(full) {
        this->framesToFull = FRAMES_TO_FULL;
        top = 0;
        bottom = this->frameBuffer->getLineCount() - 1;
    } else
        this->framesToFull--;

    if(this->frameBuffer->hasPicture()) {
        // They are black since startPicture. Repair a few rows in each frame, as
        // all at once would take 3 ms.
        if(!full)
            this->sendMargins(this->framesToFull * MARGIN_ROWS, (this->framesToFull + 1) * MARGIN_ROWS);
        this->sendCorner(full);
    }
    if(!full && !changed)
        return;

    // A line that fills several rows is sent several times
    const int topRow = this->frameBuffer->getLineRow(top);
    int row = topRow;
    for (int line = top; line <= bottom; line++)
        for (int end = this->frameBuffer->getLineRow(line + 1); row < end; row++)
            this->rowList[row] = this->frameBuffer->getSentLine(line);
    this->rowList[row] = NULL;

    this->startPixels(this->pictureX, topRow, this->pictureX + this->pictureWidth, row);
    this->givePinsToPio(this->isStretched);
    this->frameBuffer->startSend(this->dmaSPIChannel, this->dmaListChannel, &this->rowList[topRow], topRow, row - 1);
    dma_channel_set_read_addr(this->dmaListChannel, &this->rowList[topRow], true);
}

Display::~Display() {
}

void Display::clear(Color c) {
    this->frameBuffer->clear(c);
}

void Display::setPixel(Vec2 pos, const Color &c, uint8_t alpha) {
    this->frameBuffer->setPixel(pos, c, alpha);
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
