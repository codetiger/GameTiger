#include "drivers/battery.h"

#include <stdio.h>
#include <algorithm>

#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "pico/time.h"

#include "board_config.h"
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
        sleep_us(500);
    }
#endif
    printf("[Battery] Done\n");
}

Battery &Battery::instance() {
    static Battery battery;
    return battery;
}

// Display activity makes single readings swing by about 10%, so take one sample
// per frame and average them
void Battery::sample() {
#if defined(ENABLE_BATTERY_MONITOR)
    this->sampleSum += adc_read();
    if(++this->samples == SAMPLE_COUNT) {
        this->voltage = this->sampleSum * BATTERY_DIVIDER * 3.3f / ((1 << 12) * SAMPLE_COUNT);
        this->sampleSum = 0;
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

void Battery::drawLevel(Display* display) {
#ifdef ENABLE_BATTERY_MONITOR
    this->sample();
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
