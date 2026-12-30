#pragma once

#include "Game.hpp"

namespace BloodedVR::Cloud {
    void Puff(Game::Vector3 position, Game::Color tint);
    void Burst(Game::Vector3 position, Game::Color tint);
    void Tick();
}
