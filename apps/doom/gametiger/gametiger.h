// What Doom needs from the GameTiger console
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "pico/audio_i2s.h"

#ifndef __cplusplus
#define constexpr static const // The pins are for C++
#endif
#include "board_config.h"
#undef constexpr

#ifdef __cplusplus
extern "C" {
#endif

// Pixels as the display wants them: blue is in the highest bits
#define GT_PIXEL(r, g, b) ((uint16_t)((r) >> 3 | ((g) >> 2) << 5 | ((b) >> 3) << 11))

// Call it first
void gt_init(void);
void gt_leave(void) __attribute__((noreturn));

// Display. It gets one line after the other from an interrupt of the second core.
#define GT_FILL_IRQ 31
void gt_lcd_init(void);
void gt_lcd_start_core1(void); // On the second core, once GT_FILL_IRQ is enabled
// Returns memory for the next line of 320 pixels, or NULL if there is nothing to do yet.
// The interrupt comes again when there is.
uint32_t *gt_lcd_begin_line(int *line);
void gt_lcd_end_line(void);
// Whether the picture has to be sent again
bool gt_lcd_is_frame_needed(void);

// Sound
void gt_audio_init(void);
audio_buffer_t *gt_audio_take(void); // NULL if all are full
void gt_audio_give(audio_buffer_t *buffer);

// Keys, sent to Doom as the ones of a keyboard
void gt_input_poll(void);

#ifdef __cplusplus
}
#endif
