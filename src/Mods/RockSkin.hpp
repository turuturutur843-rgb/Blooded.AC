#pragma once

#include "RockShapes.hpp"

#include <array>
#include <vector>

namespace BloodedVR::Rock {
    struct Skin {
        std::vector<std::array<float, 3>> points;
        std::vector<float> light;
        std::vector<std::array<int, 4>> faces;
    };

    Skin MakeSkin(const Blocks& blocks);
}
