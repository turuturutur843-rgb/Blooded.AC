#pragma once

#include "CarParts.hpp"
#include "Scene.hpp"

#include <cstdint>
#include <vector>

namespace BloodedVR::CarItems {
    inline constexpr float kAside = 3.5f;

    bool Supported();
    void Show(const CarParts::Plan& plan, const Scene::Pose& car, float degrees, float speed);
    void Remove();
    std::vector<std::uint32_t> Ids();
}
