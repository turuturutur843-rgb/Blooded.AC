#pragma once

#include "Game.hpp"

#include <vector>

namespace BloodedVR::Others {
    const std::vector<Game::Vector3>& Heads();
    float Nearest(Game::Vector3 position);
    float Nearest(Game::Vector3 from, Game::Vector3 to);
    bool Ahead(Game::Vector3 position, Game::Vector3 way, float range);
}
