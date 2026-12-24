#ifndef _GAME_TIGER_AUDIO_H
#define _GAME_TIGER_AUDIO_H

#include "hardware/sync.h"

// Starts playing what mixSound returns. The system clock must be set before.
void initAudio();

// Keeps the interrupt that calls mixSound away while it exists
class AudioLock {
private:
    uint32_t state;
public:
    AudioLock() : state(save_and_disable_interrupts()) {}
    ~AudioLock() { restore_interrupts(this->state); }
};

#endif
