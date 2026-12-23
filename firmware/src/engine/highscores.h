#ifndef _GAME_TIGER_HIGHSCORES_H
#define _GAME_TIGER_HIGHSCORES_H

#include <stdint.h>

// High scores saved in flash, indexed by ScreenEnum
void loadHighScores();
uint32_t getHighScore(uint8_t screenId);
void saveHighScore(uint8_t screenId, uint32_t highscore);
void resetHighScores();

#endif
