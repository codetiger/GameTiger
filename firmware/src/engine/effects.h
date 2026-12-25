#ifndef _GAME_TIGER_EFFECTS_H
#define _GAME_TIGER_EFFECTS_H

#include <stdint.h>

#include "drivers/display.h"

// Small particles, and a screen that shakes
class Effects {
private:
    static constexpr int MAX_PARTICLES = 64;
    // Positions are in 1/256 pixel, and speeds in pixels per second
    struct Particle {
        int32_t x, y;
        int16_t speedX, speedY, gravity;
        uint16_t time, life; // It lives while time < life
        Color color;
    };

    Particle particles[MAX_PARTICLES] = {};
    uint8_t next = 0; // The oldest ones make space for new ones
    uint16_t shakeTime = 0, shakeLife = 0;
    uint8_t shakeStrength = 0;

public:
    // How far everything has to be drawn from its place while the screen shakes
    int8_t offsetX = 0, offsetY = 0;

    // The speed is up to 1000 pixels per second, and the gravity adds up to 2000 of
    // them in each second
    void burst(int x, int y, Color color, int count, int speed, int gravity);
    void shake(int strength, int ms);
    void update(uint16_t deltaTimeMS);
    void draw(Display *display);
    void clear() { *this = Effects(); }
};

#endif
