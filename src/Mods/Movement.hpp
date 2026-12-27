#pragma once

#include "Game.hpp"

namespace BloodedVR::Movement {
    bool LedgeAhead(Game::Vector3 way, float low, float high, float reach);
    void Register();
}
