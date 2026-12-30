#pragma once

#include "Game.hpp"

namespace BloodedVR::GrabLock {
    bool Supported();
    ::Component* Lockable(::Component* object);
    bool UsedByGame(::Component* item);
    void Lock(::Component* item, float seconds);
}
