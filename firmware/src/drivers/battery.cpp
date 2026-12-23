#include "drivers/battery.h"

#include <stdio.h>
#include <algorithm>

#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "pico/time.h"

#include "board_config.h"
#include "engine/assets.h"
#include "engine/common.h"

Battery::Battery() {
    printf("[Battery] driver loading...\n");
#if defined(ENABLE_BATTERY_MONITOR)
    gpio_init(BATTERY_POWER_PIN);
    gpio_set_dir(BATTERY_POWER_PIN, GPIO_IN);

    adc_init();
    adc_gpio_init(BATTERY_VSYS_PIN);
    adc_select_input(0);

    for (uint8_t i = 0; i < SAMPLE_COUNT; i++) {
        this->sample();
        sleep_ms(1);
    }
#endif
    printf("[Battery] Done\n");
}

Battery &Battery::instance() {
    static Battery battery;
    return battery;
}

// Takes one sample per frame. Without a battery the charger keeps cycling, which
// moves the voltage between about 3.4V and 4V every 30ms, so track the swing too.
void Battery::sample() {
#if defined(ENABLE_BATTERY_MONITOR)
    uint16_t value = adc_read();
    this->sampleSum += value;
    this->sampleMin = std::min(this->sampleMin, value);
    this->sampleMax = std::max(this->sampleMax, value);
    if(++this->samples == SAMPLE_COUNT) {
        const float toVolts = BATTERY_DIVIDER * 3.3f / (1 << 12);
        this->voltage = this->sampleSum * toVolts / SAMPLE_COUNT;
        this->swing = (this->sampleMax - this->sampleMin) * toVolts;
        this->sampleSum = 0;
        this->sampleMin = UINT16_MAX;
        this->sampleMax = 0;
        this->samples = 0;
    }
#endif
}

float Battery::getVoltage() {
    return this->voltage;
}

uint8_t Battery::getLevel() {
    float percentage = 100 * (this->voltage - EMPTY_BATTERY) / (FULL_BATTERY - EMPTY_BATTERY);
    return std::max(std::min(percentage, 100.0f), 0.0f);
}

bool Battery::isCharging() {
#if defined(ENABLE_BATTERY_MONITOR)
    return gpio_get(BATTERY_POWER_PIN);
#else
    return false;
#endif
}

bool Battery::isAttached() {
    return !this->isCharging() || this->swing < NO_BATTERY_SWING;
}

void Battery::drawLevel(Display* display) {
#ifdef ENABLE_BATTERY_MONITOR
    this->sample();
    if(!this->isAttached()) {
        alphanumfont.drawText(display, "USB", Vec2(DISPLAY_WIDTH - 8 - alphanumfont.getTextWidth("USB"), 6));
        return;
    }

    Color c = Color(0, 0, 0);
    display->fillRect(Rect2(310, 11, 4, 6), c);
    display->rect(Rect2(280, 8, 30, 12), c);
    uint8_t level = this->getLevel();
    if(level < 20)
        c = Color(180, 0, 8);
    else if(level < 50)
        c = Color(220, 116, 8);
    else if(level > 80 && this->isCharging())
        c = Color(30, 195, 6);

    display->fillRect(Rect2(282, 10, 27 * level / 100, 9), c);
#endif
}

Battery::~Battery()
{
}
