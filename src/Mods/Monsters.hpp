#pragma once

#include "Game.hpp"

namespace BloodedVR::Monsters {
    BNM::Class NewerType();
    bool Newer(::Component* monster);
    bool Ready(::Component* monster);
}
