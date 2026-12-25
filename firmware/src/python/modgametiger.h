#ifndef _GAME_TIGER_MODGAMETIGER_H
#define _GAME_TIGER_MODGAMETIGER_H

#include "py/obj.h"

// The Python module "gametiger", see docs/python_api.md

// The object for drawing that on_draw gets
extern const mp_obj_base_t gtScreen;
// Creates the module. Call it once after starting Python.
void gtInit(void);
// Call it after each on_start, when the latest music starts to play
void gtRoundStarted(void);

#endif
