#pragma once

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Quaternion.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <algorithm>
#include <cmath>

namespace BloodedVR::Wings {
    using BNM::Structures::Unity::Quaternion;
    using BNM::Structures::Unity::Vector3;

    struct Feather {
        Vector3 position;
        Vector3 direction;
    };

    struct Back {
        Vector3 position;
        Vector3 forward;
        float scale = 1.0f;

        Vector3 Way(Vector3 local) const { return Vector3(forward.z, 0.0f, -forward.x) * local.x + Vector3(0.0f, 1.0f, 0.0f) * local.y + forward * local.z; }
        Vector3 Point(Vector3 local) const { return position + Way(local) * scale; }
    };

    struct Flap {
        float phase = 0.0f;
        float effort = 0.0f;

        void Step(Vector3 velocity, float speed, float delta) {
            constexpr float kTurn = 6.2831853f;
            const float fast = std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z);
            const float wanted = std::clamp((fast - 1.5f) / 6.0f + (velocity.y > 0.5f ? 0.4f : 0.0f), 0.0f, 1.0f);
            effort += (wanted - effort) * std::min(delta * 4.0f, 1.0f);
            phase = std::fmod(phase + delta * kTurn * (0.35f + 1.6f * effort) * speed, kTurn);
        }

        float Now() const { return std::sin(phase) * (0.25f + 0.75f * effort); }
    };

    inline Feather Place(int index, int count, bool left, float flap, float span, float length) {
        constexpr float kDegree = 0.01745329f;
        const float t = count > 1 ? static_cast<float>(index) / static_cast<float>(count - 1) : 1.0f;
        const float side = left ? -1.0f : 1.0f;
        const float lift = (38.0f + 30.0f * flap) * kDegree;
        const float reach = 0.6f * span * t;
        const Vector3 arm((0.09f + std::cos(lift) * reach) * side, 0.12f + std::sin(lift) * reach - 0.16f * span * t * t, -0.17f - 0.14f * span * t);
        const float fan = (-82.0f + 104.0f * std::pow(t, 1.2f) + 24.0f * flap * (0.3f + 0.7f * t)) * kDegree;
        Vector3 way(std::cos(fan) * side, std::sin(fan), -0.22f - 0.12f * t);
        way = way / std::sqrt(way.x * way.x + way.y * way.y + way.z * way.z);
        return {arm + way * (length * 0.46f), way};
    }

    inline Quaternion Turn(Vector3 axis, Vector3 way) {
        const float dot = axis.x * way.x + axis.y * way.y + axis.z * way.z;
        if (dot < -0.9999f) {
            const Vector3 other = std::fabs(axis.x) < 0.9f ? Vector3(1.0f, 0.0f, 0.0f) : Vector3(0.0f, 1.0f, 0.0f);
            Vector3 side = Vector3::Cross(axis, other);
            side = side / std::sqrt(side.x * side.x + side.y * side.y + side.z * side.z);
            return {side.x, side.y, side.z, 0.0f};
        }
        const Vector3 cross = Vector3::Cross(axis, way);
        const float w = 1.0f + dot;
        const float size = std::sqrt(cross.x * cross.x + cross.y * cross.y + cross.z * cross.z + w * w);
        return {cross.x / size, cross.y / size, cross.z / size, w / size};
    }
}
