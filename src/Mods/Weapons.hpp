#pragma once

#include "Game.hpp"

namespace BloodedVR::Weapons {
    void Register();
    void InstallHooks();
    ::Component* HeldItem(bool left);
    bool CanSeeHeldItems();
}
