#pragma once

#include "Game.hpp"

#include <vector>

namespace BloodedVR::MenuUsers {
    void Register();
    void Tick();
    void Update(const std::vector<Game::NetPlayer*>& others);
    int Role(Game::NetPlayer* other);
}
