#pragma once

#include "Game.hpp"

#include <cstddef>

namespace BloodedVR::ItemLock {
    void Share(::Component* object);
    void Update(std::size_t others);
    void Register();
    void Tick();
}
