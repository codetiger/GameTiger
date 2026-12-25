#ifndef _GAME_TIGER_PYGAME_H
#define _GAME_TIGER_PYGAME_H

#include <stdbool.h>
#include <stdint.h>

#include "pictures.h"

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
void pgFillRect(int x, int y, int width, int height, int color, int alpha);
void pgRect(int x, int y, int width, int height, int color);
// With round corners
void pgRoundRect(int x, int y, int width, int height, int radius, int color);
// These two are in 1/16 pixels, and not over 16000
void pgLine(int x1, int y1, int x2, int y2, int width, int color);
// Closed from a part of 1024 on
void pgRing(int x, int y, int radius, int width, int part, int color);
void pgImage(int x, int y, int width, int height, const uint16_t *pixels);
// A frame of a sheet, whose size and position is the one with its empty borders
void pgSheet(const PictureSheet *sheet, int frame, int x, int y, bool flip);
typedef enum { PG_LEFT, PG_CENTER, PG_RIGHT } PgAlign;
// The outlined font has its own colors
typedef enum { PG_FONT_OUTLINED = -1, PG_FONT_SMALL, PG_FONT_NORMAL, PG_FONT_LARGE, PG_FONT_PIXEL, PG_FONT_COUNT } PgFont;
void pgText(const char *text, int length, int x, int y, int scale, PgAlign align, PgFont font, int color);
// Also at other times
int pgTextWidth(const char *text, int length, int scale, PgFont font);

// The pictures of this game, or NULL
const PicturesHeader *pgPictures(void);

// Small particles that fly in all directions, and a screen that shakes. The console
// moves and draws them.
void pgBurst(int x, int y, int color, int count, int speed, int gravity);
void pgShake(int strength, int ms);

void pgSetTickTime(int ms);
float pgTickPart(void);
// The one that was chosen in the list, starting with 1
int pgLevel(void);
// The text with the progress of an earlier game, or NULL. Only while the script starts.
const char *pgSavedData(void);
// The text has to stay in memory until the next one. It is written a bit later.
#define PG_DATA_SIZE 2048
void pgSaveData(const char *text, int length);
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
