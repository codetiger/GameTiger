#pragma once

#include <stdint.h>

#include "drivers/display.h"

class Battery {
private:
    static constexpr float FULL_BATTERY = 4.2f;
    static constexpr float EMPTY_BATTERY = 3.3f;
    static constexpr uint8_t SAMPLE_COUNT = 64;
    // Swing within one set of samples that means no battery is attached
    static constexpr float NO_BATTERY_SWING = 0.25f;

    uint32_t sampleSum = 0;
    uint16_t sampleMin = UINT16_MAX, sampleMax = 0;
    uint8_t samples = 0;
    float voltage = 0;
    float swing = 0;

    Battery();
    void sample();
    void drawBolt(Display* display, Vec2 pos);
public:
    // The driver is started on first use
    static Battery &instance();
    ~Battery();
    
    float getVoltage();
    uint8_t getLevel();
    bool isUsbConnected();
    bool isAttached();
    bool isCharging();
    void drawLevel(Display* display);
};
