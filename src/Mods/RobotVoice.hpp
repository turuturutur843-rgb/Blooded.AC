#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace BloodedVR::RobotVoice {
    inline constexpr int kRate = 16000;

    std::vector<std::int16_t> Say(const std::string& text);
}
