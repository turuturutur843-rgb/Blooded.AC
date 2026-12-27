#pragma once

#include "Game.hpp"

namespace BloodedVR::Rockets {
    bool Supported();
    bool Living(::Component* monster);
    Game::Vector3 Centre(::Component* monster);
    void Arm(::Component* rocket);
    void Fly(::Component* rocket, Game::Vector3 velocity);
    void Burst(::Component* rocket);
}
