#include "drivers/battery.h"

#include <stdio.h>
#include <algorithm>

#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "pico/time.h"

#include "board_config.h"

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

bool Battery::isUsbConnected() {
#if defined(ENABLE_BATTERY_MONITOR)
    return gpio_get(BATTERY_POWER_PIN);
#else
    return false;
#endif
}

bool Battery::isAttached() {
    return !this->isUsbConnected() || this->swing < NO_BATTERY_SWING;
}

// The charger's status is not wired to the processor, so this stays true when
// the battery is full
bool Battery::isCharging() {
    return this->isUsbConnected() && this->isAttached();
}
