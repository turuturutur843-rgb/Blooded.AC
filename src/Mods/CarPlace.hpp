#pragma once

#include "Scene.hpp"

#include <optional>
#include <vector>

namespace BloodedVR::CarPlace {
    struct Mark {
        Scene::Vector3 at;
        Scene::Vector3 seen;
        bool steady = false;
    };

    struct Spot {
        Scene::Vector3 position;
        float yaw = 0.0f;
    };

    float Heading(const Scene::Quaternion& rotation);
    std::optional<Spot> Find(const std::vector<Mark>& marks, float loose, float aside, const std::optional<Spot>& before);
}
