#pragma once

#include "Game.hpp"

namespace BloodedVR::Blast {
    void Out(Game::Vector3 from, float range, float speed, float twist = 0.0f);
    void Tick();
}
