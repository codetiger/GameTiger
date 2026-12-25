#include "engine/effects.h"

#include <algorithm>

#include "engine/common.h"
#include "engine/random.h"

void Effects::burst(int x, int y, Color color, int count, int speed, int gravity) {
    speed = std::max(std::min(speed, 1000), 1);
    count = std::min(count, MAX_PARTICLES);
    for (int i = 0; i < count; i++) {
        // In all directions: a random point in a circle
        int speedX, speedY;
        do {
            speedX = randomInt(2 * speed + 1) - speed;
            speedY = randomInt(2 * speed + 1) - speed;
        } while(speedX * speedX + speedY * speedY > speed * speed);
        const uint16_t life = 300 + randomInt(400);
        this->particles[this->next] = {x * 256, y * 256, (int16_t)speedX, (int16_t)speedY,
            (int16_t)std::max(std::min(gravity, 2000), -2000), 0, life, color};
        this->next = (this->next + 1) % MAX_PARTICLES;
    }
}

void Effects::shake(int strength, int ms) {
    this->shakeStrength = std::max(std::min(strength, 20), 0);
    this->shakeLife = std::max(std::min(ms, 5000), 0);
    this->shakeTime = 0;
}

void Effects::update(uint16_t deltaTimeMS) {
    for (Particle &particle : this->particles) {
        if(particle.time >= particle.life)
            continue;
        particle.time += deltaTimeMS;
        particle.x += particle.speedX * 256 * deltaTimeMS / 1000;
        particle.y += particle.speedY * 256 * deltaTimeMS / 1000;
        particle.speedY += particle.gravity * deltaTimeMS / 1000;
    }

    this->offsetX = this->offsetY = 0;
    if(this->shakeTime < this->shakeLife) {
        // Gets weaker until it ends
        const int strength = (this->shakeStrength * (this->shakeLife - this->shakeTime) + this->shakeLife - 1) / this->shakeLife;
        this->offsetX = randomInt(2 * strength + 1) - strength;
        this->offsetY = randomInt(2 * strength + 1) - strength;
        this->shakeTime += deltaTimeMS;
    }
}

void Effects::draw(Display *display) {
    for (const Particle &particle : this->particles) {
        if(particle.time >= particle.life)
            continue;
        // From 4 pixels to 1
        const int size = 1 + 4 * (particle.life - 1 - particle.time) / particle.life;
        const int x = (particle.x >> 8) + this->offsetX, y = (particle.y >> 8) + this->offsetY;
        // Far away ones do not fit into the numbers of a rectangle
        if(x > -size && x < DISPLAY_WIDTH && y > -size && y < DISPLAY_HEIGHT)
            display->fillRect(Rect2(x - size / 2, y - size / 2, size, size), particle.color);
    }
}
