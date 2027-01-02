#pragma once

#include <algorithm>
#include <cmath>

namespace BloodedVR {
    template <typename Vector>
    struct PetWalk {
        static constexpr float kLeave = 0.7f;
        static constexpr float kArrive = 0.08f;
        static constexpr float kLost = 8.0f;

        Vector place{0.0f, 0.0f, 0.0f};
        float yaw = 0.0f;
        float hop = 0.0f;
        bool walking = false;
        bool placed = false;

        void Step(const Vector& me, const Vector& beside, float floor, float seconds) {
            constexpr float kSlowest = 0.5f;
            constexpr float kFastest = 6.0f;
            constexpr float kHurry = 2.5f;
            constexpr float kHops = 9.0f;
            constexpr float kHopHeight = 0.06f;
            constexpr float kTurn = 8.0f;
            constexpr float kSettle = 12.0f;
            float x = beside.x - place.x;
            float z = beside.z - place.z;
            float far = std::sqrt(x * x + z * z);
            if (!placed || far > kLost || std::fabs(floor - place.y) > kLost) {
                place = beside;
                place.y = floor;
                placed = true;
                walking = false;
                x = z = far = 0.0f;
            }
            if (far > kLeave) walking = true;
            if (far < kArrive) walking = false;
            float wantedX = me.x - place.x;
            float wantedZ = me.z - place.z;
            if (walking) {
                const float step = std::min(std::clamp(far * kHurry, kSlowest, kFastest) * seconds, far);
                place.x += x / far * step;
                place.z += z / far * step;
                wantedX = x;
                wantedZ = z;
                phase += kHops * seconds;
            } else {
                phase = 0.0f;
            }
            const float top = walking ? std::fabs(std::sin(phase)) * kHopHeight : 0.0f;
            hop += (top - hop) * std::min(kSettle * 3.0f * seconds, 1.0f);
            place.y += (floor - place.y) * (1.0f - std::exp(-kSettle * seconds));
            if (wantedX * wantedX + wantedZ * wantedZ < 0.0001f) return;
            float turn = std::atan2(wantedX, wantedZ) * 57.29578f - yaw;
            turn -= std::round(turn / 360.0f) * 360.0f;
            yaw += turn * (1.0f - std::exp(-kTurn * seconds));
        }

    private:
        float phase = 0.0f;
    };
}
