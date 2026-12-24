#pragma once

#include <stdint.h>

#define M0PLUS_SCR_SEVONPEND_BITS 0x10

struct FakeScb { uint32_t scr; };
inline FakeScb fakeScb;
#define scb_hw (&fakeScb)
