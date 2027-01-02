#pragma once

#include "Game.hpp"

#include <functional>

namespace BloodedVR::Strike {
    bool Supported();
    bool One(::Component* monster);
    int Hit(const std::function<bool(Game::Vector3)>& inside);
    int Around(Game::Vector3 centre, float range);
    ::Component* Nearest(Game::Vector3 centre, float range);
    float Away(Game::Vector3 position, Game::Vector3 from, Game::Vector3 to);
}
