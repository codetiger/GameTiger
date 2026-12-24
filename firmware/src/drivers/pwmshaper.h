#ifndef _GAME_TIGER_PWMSHAPER_H
#define _GAME_TIGER_PWMSHAPER_H

#include <stdint.h>

// Turns samples into PWM levels. The amplifier input takes only a small part of
// the PWM range, so there are few levels to choose from. Each sample is spread
// over several levels, and the rounding error of one is added to the next. This
// moves the noise to frequencies that nobody can hear.
class PwmShaper {
public:
    static constexpr int LEVELS_PER_SAMPLE = 8;
    // The level for silence, and the largest distance from it. The amplifier has
    // a gain of 16, so 20 of 256 levels (0.26 V) reach its limit of about 4 V.
    // The low center keeps the PWM signal itself away from the amplifier.
    static constexpr int CENTER = 40, AMPLITUDE = 20;

private:
    static constexpr int32_t FULL_CENTER = CENTER << 16;
    // Raises the center slowly after power on, as a jump would be a loud pop
    static constexpr int32_t RISE = 100 * LEVELS_PER_SAMPLE;
    int32_t center = 0, last = 0;
    uint32_t error = 0;

public:
    // Writes LEVELS_PER_SAMPLE levels for each sample
    inline void convert(const int16_t *samples, uint16_t *levels, int count) {
        for (int i = 0; i < count; i++) {
            if(this->center < FULL_CENTER)
                this->center = this->center + RISE < FULL_CENTER ? this->center + RISE : FULL_CENTER;
            int32_t next = this->center + samples[i] * (AMPLITUDE * 2);
            if(next < 0)
                next = 0;
            int32_t change = (next - this->last) / LEVELS_PER_SAMPLE;
            int32_t value = this->last;
            for (int j = 0; j < LEVELS_PER_SAMPLE; j++) {
                value += change;
                uint32_t wanted = value + this->error;
                *levels++ = wanted >> 16;
                this->error = wanted & 0xffff;
            }
            this->last = next;
        }
    }
};

#endif
