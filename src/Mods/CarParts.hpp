#pragma once

#include "CarCabin.hpp"

#include <array>
#include <vector>

namespace BloodedVR::CarParts {
    struct Piece {
        const char* id = "";
        std::array<float, 3> at{};
        std::array<float, 4> turn{0.0f, 0.0f, 0.0f, 1.0f};
        float scale = 1.0f;
        int hue = 0;
        int strength = 0;
        bool rotor = false;
    };

    struct Plan {
        std::vector<Piece> pieces;
        std::array<float, 3> hub{};
        bool upright = false;
    };

    Plan Make(int kind, const Canvas::Colour& accent, const CarCabin::Fit& fit);
    std::array<float, 3> Turned(const std::array<float, 4>& turn, const std::array<float, 3>& way);
    std::array<float, 4> Joined(const std::array<float, 4>& first, const std::array<float, 4>& then);
    Piece Placed(const Plan& plan, std::size_t index, float degrees);
}
