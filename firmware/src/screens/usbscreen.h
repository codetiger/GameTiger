#pragma once

#include "drivers/display.h"

// Part of the settings. Shares the microSD card with a computer while it is open.
class UsbScreen
{
private:
    bool hasCard, isLeaving = false;

public:
    UsbScreen();
    ~UsbScreen();

    void draw(Display *display);
    // Returns true when the player leaves
    bool keyPressed(uint8_t key);
};
