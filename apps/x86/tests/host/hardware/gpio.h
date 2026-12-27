#pragma once
#include <stdint.h>
// Replaces the headers of the SDK for ui_test.cpp
constexpr int GPIO_IN = 0, GPIO_OUT = 1, GPIO_FUNC_SPI = 1;
inline bool pinLevels[32];
inline void gpio_init(int) {}
inline void gpio_set_dir(int, int) {}
inline void gpio_pull_up(int) {}
inline void gpio_set_function(int, int) {}
inline void gpio_put(int pin, bool value) { pinLevels[pin] = value; }
inline bool gpio_get(int) { return true; }
