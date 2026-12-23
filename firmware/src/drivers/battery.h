#pragma once

#include <stdint.h>

#include "drivers/display.h"

class Battery {
private:
    static constexpr float FULL_BATTERY = 4.2f;
    static constexpr float EMPTY_BATTERY = 3.3f;
    static constexpr uint8_t SAMPLE_COUNT = 64;

    uint32_t sampleSum = 0;
    uint8_t samples = 0;
    float voltage = 0;

    Battery();
    void sample();
public:
    // The driver is started on first use
    static Battery &instance();
    ~Battery();
    
    float getVoltage();
    uint8_t getLevel();
    bool isCharging();
    void drawLevel(Display* display);
};
