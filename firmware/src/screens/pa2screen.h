#pragma once

#include <memory>

#include "engine/game.h"
#include "engine/level.h"

class PixelAdventureScreen : public Game
{
private:
    std::unique_ptr<Level> level;

    void loadLevel(uint8_t level);

    void onStart() override;
    void onUpdate(uint16_t deltaTimeMS) override;
    void onDraw(Display *display) override;
    void onKey(uint8_t key) override;
    void onKeyHeld(uint8_t key) override;
    void onKeyReleased(uint8_t key) override;
public:
    using Game::Game;
};
