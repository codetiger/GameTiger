#pragma once
#include <stdint.h>
struct Watchdog { uint32_t scratch[8]; };
inline Watchdog watchdogRegisters, *watchdog_hw = &watchdogRegisters;
inline void watchdog_reboot(uint32_t, uint32_t, uint32_t) {}
inline void tight_loop_contents() {}
