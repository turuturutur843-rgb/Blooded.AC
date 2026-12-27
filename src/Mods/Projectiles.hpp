#pragma once

#include "Game.hpp"

namespace BloodedVR::Projectiles {
    ::Component* Launch(int kind, Game::Vector3 position, Game::Vector3 direction, float speed);
    void Register();
}
