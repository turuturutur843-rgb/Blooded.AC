#pragma once

#include <BNM/UserSettings/GlobalSettings.hpp>
#include <BNM/UnityStructures/Quaternion.hpp>
#include <BNM/UnityStructures/Vector3.hpp>

#include <cmath>

namespace BloodedVR::Instruments {
    using BNM::Structures::Unity::Quaternion;
    using BNM::Structures::Unity::Vector3;

    struct Shape {
        Vector3 point{0.0f, 0.0f, 0.0f};
        Quaternion rest;
    };

    inline Quaternion Undo(Quaternion turn) { return Quaternion(-turn.x, -turn.y, -turn.z, turn.w); }

    inline Quaternion Facing(Vector3 forward, Vector3 up) {
        const Vector3 z = Vector3::Normalize(forward);
        const Vector3 x = Vector3::Normalize(Vector3::Cross(up, z));
        const Vector3 y = Vector3::Cross(z, x);
        if (x.x + y.y + z.z > 0.0f) {
            const float s = std::sqrt(1.0f + x.x + y.y + z.z) * 2.0f;
            return Quaternion((y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4.0f);
        }
        if (x.x > y.y && x.x > z.z) {
            const float s = std::sqrt(1.0f + x.x - y.y - z.z) * 2.0f;
            return Quaternion(s / 4.0f, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s);
        }
        if (y.y > z.z) {
            const float s = std::sqrt(1.0f + y.y - x.x - z.z) * 2.0f;
            return Quaternion((y.x + x.y) / s, s / 4.0f, (z.y + y.z) / s, (z.x - x.z) / s);
        }
        const float s = std::sqrt(1.0f + z.z - x.x - y.y) * 2.0f;
        return Quaternion((z.x + x.z) / s, (z.y + y.z) / s, s / 4.0f, (x.y - y.x) / s);
    }

    inline Quaternion Yaw(Vector3 forward) {
        const float half = std::sqrt(std::fmax(0.0f, (1.0f - forward.z) * 0.5f));
        return Quaternion(0.0f, forward.x < 0.0f ? -half : half, 0.0f, std::sqrt(std::fmax(0.0f, (1.0f + forward.z) * 0.5f)));
    }

    inline Shape StandUp(Vector3 up, Vector3 side, Vector3 middle) {
        Shape shape{middle, {}};
        const Vector3 ahead = Vector3::Cross(side, up);
        if (ahead.sqrMagnitude() > 0.0001f) shape.rest = Undo(Facing(ahead, up));
        return shape;
    }

    inline Shape HoldNeck(Quaternion fret, Vector3 end, Vector3 strings) {
        const bool sideways = std::fabs(strings.x) > std::fabs(strings.y) + 0.005f;
        const Vector3 neck = Vector3::Normalize(Vector3(1.0f, -0.25f, 0.0f));
        const Vector3 front(0.0f, 0.0f, 1.0f);
        const Vector3 up = sideways ? Vector3::Cross(neck, front) * (strings.x < 0.0f ? -1.0f : 1.0f) : front * (strings.y < -0.005f ? -1.0f : 1.0f);
        return {end, Facing(neck, up) * Undo(fret)};
    }
}
