#pragma once

#include <stdint.h>

// The tests only notice that a program would start
inline int programStarts, programVolume;
inline uint32_t programFile;
inline void startProgram(int volume, uint32_t fileId) {
    programStarts++;
    programVolume = volume;
    programFile = fileId;
}
