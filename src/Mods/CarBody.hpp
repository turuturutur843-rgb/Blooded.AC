#pragma once

#include "CarCabin.hpp"

#include <array>
#include <vector>

namespace BloodedVR::CarBody {
    struct Hub {
        std::array<float, 3> at{};
        float radius = 0.3f;
        bool steers = false;
        bool left = false;
    };

    struct Outside {
        Canvas::Mesh body;
        Canvas::Mesh marks;
        Canvas::Mesh windows;
        Canvas::Mesh wheel;
        std::vector<Hub> hubs;
        bool legs = false;
    };

    inline constexpr std::size_t kMostWheels = 4;

    Outside Build(int kind, const Canvas::Colour& accent, const CarCabin::Fit& fit);
    float Raise(int kind);
    float Under(int kind);
}
