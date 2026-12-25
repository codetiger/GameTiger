#ifndef _GAME_TIGER_PYRUNNER_H
#define _GAME_TIGER_PYRUNNER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Runs one Python game. Python needs a larger stack than the firmware has, so call
// all of these on one with stackSize bytes.

#ifdef __cplusplus
extern "C" {
#endif

// The functions of a game in Python that the console calls
typedef enum { PY_ON_START, PY_ON_DRAW, PY_ON_TICK, PY_ON_UPDATE, PY_ON_KEY, PY_ON_KEY_HELD, PY_ON_KEY_RELEASED } PyEvent;
typedef enum { PY_OK, PY_ERROR, PY_STOPPED } PyResult;

// Of the last PY_ERROR. The line is 0 if it is not known. The text needs a buffer of
// PY_ERROR_SIZE bytes, which must be set before pyStart.
#define PY_ERROR_SIZE 128
extern char *pyError;
extern int pyErrorLine;

// Uses the memory until pyEnd
void pyStart(void *memory, size_t size, size_t stackSize);
// Runs the script, which has to call "run" with the class of the game
PyResult pyLoad(const char *source, size_t length);
// The argument is a key or a time, and only used for the events that have one.
// Does nothing if the game does not have the function, except for on_start and
// on_draw.
PyResult pyCall(PyEvent event, int argument);
// Frees the memory that the game no longer uses. Returns how much it uses.
size_t pyCollect(void);
void pyEnd(void);

#ifdef __cplusplus
}
#endif

#endif
