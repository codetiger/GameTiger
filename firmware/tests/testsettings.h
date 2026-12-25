#pragma once

// Replaces engine/savedata.cpp

#include "engine/savedata.h"

static Settings testSettings;
static uint32_t testHighScore;
const Settings &getSettings() { return testSettings; }
void saveSettings(const Settings &settings) { testSettings = settings; }
uint32_t getHighScore(uint8_t screenId) { return testHighScore; }
