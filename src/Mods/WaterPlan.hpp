#pragma once

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <algorithm>
#include <cmath>

namespace BloodedVR::WaterShapes {
    using BNM::Structures::Unity::Vector3;

    enum Shape { kWall, kDome, kFountain, kRing };

    inline constexpr float kGravity = 9.81f;
    inline constexpr float kLongest = 2.9f;
    inline constexpr float kHalfTurn = 3.1415927f;

    struct Drop {
        Vector3 from;
        Vector3 speed;
        float time = 0.0f;

        Vector3 At(float t) const { return from + speed * t + Vector3(0.0f, -0.5f * kGravity * t * t, 0.0f); }
        Vector3 SpeedAt(float t) const { return speed + Vector3(0.0f, -kGravity * t, 0.0f); }
    };

    struct Place {
        Vector3 base;
        Vector3 across{1.0f, 0.0f, 0.0f};
        float size = 1.0f;
    };

    inline bool Follows(Shape shape) { return shape == kDome || shape == kRing; }

    inline float PerSecond(Shape shape, float size) {
        constexpr float rates[] = {30.0f, 26.0f, 26.0f, 34.0f};
        return rates[shape] / std::sqrt(std::max(size, 1.0f));
    }

    inline float Share(int index, double step = 0.6180339887498949) { return static_cast<float>(std::fmod(static_cast<double>(index) * step, 1.0)); }
    inline float OtherShare(int index) { return Share(index, 0.7548776662466927); }

    inline Vector3 Ring(float angle, float radius, float height = 0.0f) { return {std::cos(angle) * radius, height, std::sin(angle) * radius}; }

    inline Vector3 Ball(int index) {
        const float height = 1.0f - 2.0f * OtherShare(index);
        return Ring(Share(index) * 2.0f * kHalfTurn, std::sqrt(std::max(1.0f - height * height, 0.0f)), height);
    }

    inline Drop Throw(Vector3 from, Vector3 to, float time) {
        const float flight = std::clamp(time, 0.05f, kLongest);
        return {from, (to - from) / flight + Vector3(0.0f, 0.5f * kGravity * flight, 0.0f), flight};
    }

    inline Drop Arc(Vector3 from, Vector3 to, float top) {
        const float climb = std::max(top, 0.05f);
        const float up = std::sqrt(2.0f * kGravity * climb);
        const float time = std::min(2.0f * up / kGravity, kLongest);
        return {from, Vector3((to.x - from.x) / time, up, (to.z - from.z) / time), time};
    }

    inline Drop Next(Shape shape, int index, float grown, const Place& place) {
        const float share = Share(index);
        const float other = OtherShare(index);
        const float angle = share * 2.0f * kHalfTurn;
        const auto around = [&place](float turn, float radius, float height) {
            return place.base + Vector3(std::cos(turn) * radius, height, std::sin(turn) * radius) * place.size;
        };
        const float height = grown * place.size;
        switch (shape) {
            case kDome: {
                const float half = 0.95f + 0.62f * other;
                return Arc(around(angle, 2.3f, 0.0f), around(angle + half * 2.0f, 2.3f, 0.0f), 2.9f * std::sin(half) * height);
            }
            case kFountain:
                if (index % 3 == 0) return Arc(place.base, around(angle, 0.15f, 0.0f), 3.2f * height);
                return Arc(place.base, around(angle, 1.6f, 0.0f), 2.2f * height);
            case kRing: return Arc(around(angle, 1.7f, 0.7f), around(angle + 1.2f, 1.7f, 0.7f), 0.69f * height);
            default: {
                const Vector3 from = place.base + place.across * ((share - 0.5f) * 4.0f * place.size * (0.35f + 0.65f * grown));
                return Arc(from, from, 2.3f * (0.55f + 0.45f * other) * height);
            }
        }
    }
}
