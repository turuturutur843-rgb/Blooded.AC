#pragma once

#include "Game.hpp"

#include <string>

namespace BloodedVR::Monsters {
    BNM::Class NewerType();
    bool Newer(::Component* monster);
    bool Ready(::Component* monster);
    bool CanSpawn();
    void Spawn(const std::string& controller, Game::Vector3 position);
    void Tick();
}
