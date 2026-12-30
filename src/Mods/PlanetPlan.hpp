#pragma once

#include "WaterPlan.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace BloodedVR::PlanetPlan {
    using WaterShapes::Vector3;

    inline constexpr float kGolden = 2.3999632f;

    inline float Radius(int rocks) {
        constexpr float kCovered = 2.2f;
        return std::sqrt(static_cast<float>(rocks) * kCovered / (4.0f * WaterShapes::kHalfTurn));
    }

    inline int Mixed(int index, int count) {
        int step = std::max(static_cast<int>(static_cast<float>(count) * 0.618f), 1);
        while (std::gcd(step, count) != 1) ++step;
        return index * step % count;
    }

    inline Vector3 Slot(int index, int count) {
        const float height = 1.0f - 2.0f * (static_cast<float>(index) + 0.5f) / static_cast<float>(count);
        return WaterShapes::Ring(static_cast<float>(index) * kGolden, std::sqrt(std::max(1.0f - height * height, 0.0f)), height);
    }

    inline Vector3 Spot(int index) { return WaterShapes::Ring(static_cast<float>(index) * kGolden, 3.5f + 5.5f * WaterShapes::OtherShare(index)); }

    inline Vector3 Climb(Vector3 from, Vector3 to, Vector3 centre, float share) {
        const float gone = share * share;
        const float turn = 4.0f * gone * (1.0f - gone);
        const Vector3 straight = Vector3::Lerp(from, to, gone);
        const float x = straight.x - centre.x;
        const float z = straight.z - centre.z;
        return {centre.x + x * std::cos(turn) - z * std::sin(turn), straight.y, centre.z + x * std::sin(turn) + z * std::cos(turn)};
    }
}
