#ifndef _GAME_TIGER_PYGAME_H
#define _GAME_TIGER_PYGAME_H

#include <stdbool.h>
#include <stdint.h>

// What the Python module "gametiger" needs from the console. Colors are 0xRRGGBB.

#ifdef __cplusplus
extern "C" {
#endif

// A pixel of an image that is not drawn. No color is converted to this one.
#define PG_TRANSPARENT 0x0020
uint16_t pgColor(int color);

// Only while the game draws, otherwise the others in this group must not be called
bool pgCanDraw(void);
void pgClear(int color);
void pgFillRect(int x, int y, int width, int height, int color);
void pgRect(int x, int y, int width, int height, int color);
void pgImage(int x, int y, int width, int height, const uint16_t *pixels);
typedef enum { PG_LEFT, PG_CENTER, PG_RIGHT } PgAlign;
// The outlined font has its own colors
typedef enum { PG_FONT_OUTLINED = -1, PG_FONT_SMALL, PG_FONT_NORMAL, PG_FONT_LARGE, PG_FONT_PIXEL, PG_FONT_COUNT } PgFont;
void pgText(const char *text, int length, int x, int y, int scale, PgAlign align, PgFont font, int color);
// Also at other times
int pgTextWidth(const char *text, int length, int scale, PgFont font);

void pgSetTickTime(int ms);
void pgWaitForStart(void);
void pgPause(void);
void pgGameOver(const char *text, int length, int sound);
bool pgIsPlaying(void);
bool pgIsHeld(int key);
void pgSetKeyRepeat(int delayMS, int intervalMS);
// The texts must stay in memory until the next round, or until the game is left
void pgSetMusic(const char *melody, const char *bass);
void pgSetScore(int score);
int pgScore(void);
int pgHighScore(void);

#define PG_SOUND_LOSE 10
#define PG_SOUND_WIN 9
#define PG_SOUND_COUNT 11
void pgPlaySound(int sound);
int pgRandom(int count);

// Asked while a script runs, whether the player wants to stop it
bool pgShouldStop(void);

#ifdef __cplusplus
}
#endif

#endif
