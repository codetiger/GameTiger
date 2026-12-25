#pragma once

// The tests only notice that a program would start
inline int programStarts, programVolume;
inline void startProgram(int volume) {
    programStarts++;
    programVolume = volume;
}
