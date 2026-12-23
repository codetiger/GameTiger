#pragma once

#include <stdint.h>

#include "drivers/display.h"

class Battery {
private:
    const float FULL_BATTERY = 4.25;
    const float EMPTY_BATTERY = 2.54;

    uint8_t levelCached = 0;
    uint32_t lastCachedTime = 0;
public:
    Battery();
    ~Battery();
    
    uint8_t getLevel();
    bool isCharging();
    void drawLevel(Display* display);
};
