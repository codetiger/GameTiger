#ifndef _GAME_TIGER_SAVEDATA_H
#define _GAME_TIGER_SAVEDATA_H

#include <stdint.h>

#define MAX_VOLUME 10

struct __attribute__((packed)) Settings {
    uint8_t volume = 7; // 0 (off) to MAX_VOLUME
    uint8_t music = 1;  // 0 (off) or 1
};

// Loads settings and high scores from flash. Uses the defaults if nothing has
// been saved, and takes over the high scores of older firmware.
void loadSaveData();

const Settings &getSettings();
void saveSettings(const Settings &settings);

// High scores are indexed by ScreenEnum
uint32_t getHighScore(uint8_t screenId);
void saveHighScore(uint8_t screenId, uint32_t highscore);
void resetHighScores();

#endif
