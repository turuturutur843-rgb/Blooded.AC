#pragma once

#include "WingShape.hpp"

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Quaternion.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <array>
#include <cmath>
#include <cstddef>

namespace BloodedVR::Figure {
    using BNM::Structures::Unity::Quaternion;
    using BNM::Structures::Unity::Vector3;

    enum Part : std::size_t { kHead, kTorso, kLeftArm, kRightArm, kLeftLeg, kRightLeg, kParts };

    inline constexpr const char* kItems[kParts] = {
            "item_mannequin_head", "item_mannequin_torso", "item_mannequin_arm_left", "item_mannequin_arm_right", "item_mannequin_leg_left", "item_mannequin_leg_right",
    };
    inline constexpr float kHips = 1.04f;
    inline constexpr float kNeck = 0.67f;
    inline constexpr float kShoulder = 0.47f;
    inline constexpr float kShoulderSide = 0.27f;
    inline constexpr float kArm = 0.81f;

    struct Stance {
        Vector3 hips;
        Vector3 ahead{0.0f, 0.0f, 1.0f};
        float scale = 1.0f;
        Quaternion head{0.0f, 0.0f, 0.0f, 1.0f};
        Vector3 leftArm{0.0f, -1.0f, 0.0f};
        Vector3 rightArm{0.0f, -1.0f, 0.0f};
        float stride = 0.0f;

        Vector3 Side() const { return {ahead.z, 0.0f, -ahead.x}; }
        Vector3 Shoulder(bool left) const { return hips + Vector3(0.0f, kShoulder * scale, 0.0f) + Side() * ((left ? -kShoulderSide : kShoulderSide) * scale); }
        Vector3 Fist(bool left) const { return Shoulder(left) + (left ? leftArm : rightArm) * (kArm * scale); }
    };

    struct Placed {
        Vector3 position;
        Quaternion rotation;
    };

    inline Quaternion Upright(Vector3 ahead) {
        const float half = std::atan2(ahead.x, ahead.z) * 0.5f;
        return {0.0f, std::sin(half), 0.0f, std::cos(half)};
    }

    inline std::array<Placed, kParts> Place(const Stance& stance) {
        constexpr float kTorsoMiddle = 0.28f;
        constexpr float kLegSide = 0.11f;
        const Vector3 along(0.0f, 0.0f, 1.0f);
        const Quaternion upright = Upright(stance.ahead);
        const auto leg = [&](float side) {
            const float swing = side * stance.stride * 0.5f;
            const Quaternion step(std::sin(swing), 0.0f, 0.0f, std::cos(swing));
            return Placed{stance.hips + stance.Side() * (side * kLegSide * stance.scale), upright * step};
        };
        std::array<Placed, kParts> parts;
        parts[kHead] = {stance.hips + Vector3(0.0f, kNeck * stance.scale, 0.0f), stance.head};
        parts[kTorso] = {stance.hips + Vector3(0.0f, kTorsoMiddle * stance.scale, 0.0f), upright};
        parts[kLeftArm] = {stance.Shoulder(true), Wings::Turn(along, stance.leftArm)};
        parts[kRightArm] = {stance.Shoulder(false), Wings::Turn(along, stance.rightArm)};
        parts[kLeftLeg] = leg(-1.0f);
        parts[kRightLeg] = leg(1.0f);
        return parts;
    }
}
