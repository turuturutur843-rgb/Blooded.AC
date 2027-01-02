#pragma once

#include "CarModel.hpp"
#include "EngineSound.hpp"

#include <optional>
#include <vector>

namespace BloodedVR::CarNote {
    struct Look {
        int kind = 0;
        Canvas::Colour accent{};
        CarCabin::Fit fit;
        float size = 1.0f;
        bool mic = false;
        float idle = 800.0f;
        float redline = 7000.0f;
        EngineSound::Tune tune;
    };

    struct Live {
        EngineSound::State sound;
        CarModel::Moves moves;
    };

    std::vector<int> Write(const Look& look);
    std::vector<int> Write(const Live& live);
    std::optional<Look> ReadLook(const std::vector<int>& numbers);
    std::optional<Live> ReadLive(const std::vector<int>& numbers, const Look& look);
    Live Between(const Live& from, const Live& to, float share);
}
