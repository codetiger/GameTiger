// The small part of the audio library of the Pico that Doom uses, see gt_audio.c
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint8_t *bytes;
    size_t size;
} mem_buffer_t;

typedef struct audio_buffer {
    mem_buffer_t *buffer;
    uint32_t sample_count;
    uint32_t max_sample_count;
} audio_buffer_t;
