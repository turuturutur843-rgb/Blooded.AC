#pragma once

#include "Game.hpp"

namespace BloodedVR::Game {
    template <typename Replacement, typename Original>
    void Hook(const char* type, const char* name, int parameters, Replacement replacement, Original& original) {
        const BNM::Class owner = Find(type);
        if (!owner.IsValid()) return;
        const auto method = owner.GetMethod(name, parameters);
        if (method.IsValid()) BNM::BasicHook(method, replacement, original);
    }
}
