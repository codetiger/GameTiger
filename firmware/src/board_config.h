#ifndef _GAME_TIGER_BOARD_CONFIG_H
#define _GAME_TIGER_BOARD_CONFIG_H

#include <stdint.h>

// GPIO assignments of the GameTiger PCB

// Display (ST7789 on spi0)
constexpr uint8_t DISPLAY_DC_PIN = 0;
constexpr uint8_t DISPLAY_CS_PIN = 1;
constexpr uint8_t DISPLAY_SCK_PIN = 2;
constexpr uint8_t DISPLAY_MOSI_PIN = 3;
constexpr uint8_t DISPLAY_RST_PIN = 4;

// Keypad
constexpr uint8_t KEY_UP_PIN = 17;
constexpr uint8_t KEY_DOWN_PIN = 20;
constexpr uint8_t KEY_LEFT_PIN = 19;
constexpr uint8_t KEY_RIGHT_PIN = 18;
constexpr uint8_t KEY_A_PIN = 6;
constexpr uint8_t KEY_B_PIN = 7;
constexpr uint8_t KEY_START_PIN = 8;
constexpr uint8_t KEY_SELECT_PIN = 9;

// Speaker, through a PAM8302A amplifier
constexpr uint8_t AUDIO_PIN = 5;

// microSD card. Its switch that detects a card (GPIO 21) is not used.
constexpr uint8_t SD_CLK_PIN = 22;
constexpr uint8_t SD_MISO_PIN = 23;
constexpr uint8_t SD_MOSI_PIN = 24;
constexpr uint8_t SD_CS_PIN = 25;

// Battery
#define ENABLE_BATTERY_MONITOR
constexpr uint8_t BATTERY_VSYS_PIN = 26;
constexpr uint8_t BATTERY_POWER_PIN = 16;
// The battery voltage is halved by two 100K resistors before it reaches the ADC
constexpr float BATTERY_DIVIDER = 2.0f;

#endif
