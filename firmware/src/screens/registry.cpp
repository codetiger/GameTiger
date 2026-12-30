#include "screens/registry.h"

#include "screens/aboutscreen.h"
#include "screens/appscreen.h"
#include "screens/settingsscreen.h"

template <class T>
static Screen *create(ReturnCallback rcb, HighScoreCallback hscb, uint32_t highscore, uint8_t option) {
    return new T(rcb, hscb, highscore, option);
}

// Python, the emulators and the videos are programs on the card too
const ScreenInfo screenRegistry[] = {
    // The programs on the card take this place, each with its own name and icon
    {APPSCREEN, "Programs", "From SD card", 0, create<AppScreen>, 0, {}},
    {SETTINGSSCREEN, "Settings", "Sound, USB", 0, create<SettingsScreen>, 0, {}, false, 0xc8801c},
    {ABOUTSCREEN, "About", "Who made this", 1, create<AboutScreen>, 0, {}, false, 0x2c6cd8},
};

const uint8_t screenCount = sizeof(screenRegistry) / sizeof(screenRegistry[0]);
const uint8_t homeScreenCount = 3;
static_assert(3 <= MAX_HOME_SCREENS);

int8_t findScreen(uint8_t screenId) {
    for (uint8_t i = 0; i < screenCount; i++)
        if(screenRegistry[i].id == screenId)
            return i;
    return -1;
}
