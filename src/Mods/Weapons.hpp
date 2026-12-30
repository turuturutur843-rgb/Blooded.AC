#pragma once

#include "Game.hpp"

namespace BloodedVR::Weapons {
    void Register();
    void InstallHooks();
    ::Component* HeldItem(bool left);
    ::Component* Part(::Component* item, const char* type);
    int LoadedBullets(::Component* revolver);
    int FullCylinder(::Component* revolver);
    bool HasFlare(::Component* gun);
    bool CanSeeHeldItems();
}
