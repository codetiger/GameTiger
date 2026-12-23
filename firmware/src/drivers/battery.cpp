#include "drivers/battery.h"

#include <stdio.h>
#include <time.h>
#include <algorithm>

#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "pico/time.h"

#include "board_config.h"
#include "engine/common.h"

Battery::Battery() {
    printf("[Battery] driver loading...\n");
#if defined(ENABLE_BATTERY_MONITOR)
    this->lastCachedTime = to_ms_since_boot(get_absolute_time()) - 12000;
    gpio_init(BATTERY_POWER_PIN);
    gpio_set_dir(BATTERY_POWER_PIN, GPIO_IN);

    adc_init();
    adc_gpio_init(BATTERY_VSYS_PIN);
    adc_select_input(0);
#endif
    printf("[Battery] Done\n");
}

uint8_t Battery::getLevel() {
#if defined(ENABLE_BATTERY_MONITOR)
    uint8_t timeDiffSec = (to_ms_since_boot(get_absolute_time()) - this->lastCachedTime) / CLOCKS_PER_SEC;
    if(timeDiffSec > 10) {
        adc_select_input(0);
        float voltage = adc_read() * 3 * 3.3f / (1 << 12);
        uint8_t percentage = 100 * ((voltage - EMPTY_BATTERY) / (FULL_BATTERY - EMPTY_BATTERY));
        this->levelCached = std::max(std::min((uint8_t)100, percentage), (uint8_t)0);
        this->lastCachedTime = to_ms_since_boot(get_absolute_time());
    }
#endif
    return this->levelCached;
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

    display->fillRect(Rect2(282, 10, 27 * this->getLevel() / 100, 9), c);
#endif
}

Battery::~Battery()
{
}
