#pragma once

#include "RoyaleTypes.hpp"
#include "Scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace BloodedVR::Royale {
    using Scene::Pose;
    using Scene::Quaternion;

    inline constexpr float kDegrees = 57.29578f;
    inline constexpr int kSecondSlot = 1;
    inline constexpr int kGunLeft = 2;
    inline constexpr int kGliding = 4;
    inline constexpr int kReloading = 8;
    inline constexpr int kEmoting = 16;
    inline constexpr int kRiding = 32;
    inline constexpr int kShotRounds = 1000;

    inline Quaternion Undo(Quaternion turn) { return {-turn.x, -turn.y, -turn.z, turn.w}; }

    inline float Mix(float from, float to, float part) { return from + (to - from) * part; }

    inline float MixTurn(float from, float to, float part) { return from + std::remainder(to - from, 360.0f) * part; }

    inline Vector3 Mix(Vector3 from, Vector3 to, float part) { return from + (to - from) * part; }

    inline Vector3 Angles(Quaternion turn) {
        const Vector3 ahead = Scene::Turn(turn, {0, 0, 1});
        const float pitch = -std::asin(std::clamp(ahead.y, -1.0f, 1.0f)) * kDegrees;
        const float yaw = std::atan2(ahead.x, ahead.z) * kDegrees;
        const Quaternion level = Scene::Euler(pitch, yaw, 0.0f);
        const Vector3 up = Scene::Turn(turn, {0, 1, 0});
        return {pitch, yaw, std::atan2(-Vector3::Dot(up, Scene::Turn(level, {1, 0, 0})), Vector3::Dot(up, Scene::Turn(level, {0, 1, 0}))) * kDegrees};
    }

    inline float Yaw(Vector3 way) { return std::atan2(way.x, way.z) * kDegrees; }

    struct Path {
        Vector3 from;
        Vector3 to;
        double ride;

        explicit Path(const Match& match) : from(match.bus[0], match.high, match.bus[1]), to(match.bus[2], match.high, match.bus[3]), ride(std::max(match.ride, 1.0)) {}

        Vector3 At(double time) const { return from + (to - from) * static_cast<float>(time / ride); }
        Vector3 Way() const { return Vector3::Normalize(to - from); }
        Quaternion Turn() const { return Scene::Look(to - from); }
    };

    inline Circle RingAt(const Ring& ring, double now) {
        const auto part = static_cast<float>(std::clamp((now - ring.begin - ring.wait) / ring.shrink, 0.0, 1.0));
        return {Mix(ring.from.x, ring.to.x, part), Mix(ring.from.z, ring.to.z, part), Mix(ring.from.radius, ring.to.radius, part)};
    }

    inline float Outside(const Circle& ring, Vector3 place) { return std::hypot(place.x - ring.x, place.z - ring.z) - ring.radius; }

    struct Stance {
        int flags = 0;
        Vector3 head{0, 0, 0};
        float yaw = 0.0f;
        float pitch = 0.0f;
        Vector3 left{-0.2f, -0.25f, 0.2f};
        Vector3 right{0.2f, -0.25f, 0.2f};
        Vector3 gun{0, 0, 0};
        int shots = 0;

        bool Has(int flag) const { return (flags & flag) != 0; }

        std::array<int, kPoseNumbers> Pack() const {
            const auto cm = [](float metres) { return static_cast<int>(std::lround(std::clamp(metres * 100.0f, -59000.0f, 59000.0f))); };
            const auto whole = [](float degrees) { return static_cast<int>(std::lround(degrees)); };
            return {flags, cm(head.x), cm(head.y), cm(head.z), whole(yaw), whole(pitch), cm(left.x), cm(left.y), cm(left.z), cm(right.x), cm(right.y), cm(right.z), whole(gun.y), whole(gun.x), whole(gun.z), shots};
        }

        static Stance Unpack(const std::array<int, kPoseNumbers>& n) {
            const auto metres = [&n](std::size_t at) { return Vector3(static_cast<float>(n[at]) * 0.01f, static_cast<float>(n[at + 1]) * 0.01f, static_cast<float>(n[at + 2]) * 0.01f); };
            const auto real = [&n](std::size_t at) { return static_cast<float>(n[at]); };
            return {n[0], metres(1), real(4), real(5), metres(6), metres(9), {real(13), real(12), real(14)}, n[15]};
        }

        static Stance Between(const Stance& from, const Stance& to, float part) {
            Stance mixed = to;
            if (from.Has(kRiding) != to.Has(kRiding)) return mixed;
            mixed.head = Mix(from.head, to.head, part);
            mixed.yaw = MixTurn(from.yaw, to.yaw, part);
            mixed.pitch = Mix(from.pitch, to.pitch, part);
            mixed.left = Mix(from.left, to.left, part);
            mixed.right = Mix(from.right, to.right, part);
            mixed.gun = {Mix(from.gun.x, to.gun.x, part), MixTurn(from.gun.y, to.gun.y, part), MixTurn(from.gun.z, to.gun.z, part)};
            return mixed;
        }
    };

    struct Target {
        int number = 0;
        Vector3 head{0, 0, 0};
    };

    struct Strike {
        int number = 0;
        float far = 0.0f;
        bool head = false;
    };

    inline std::optional<float> HitBall(Vector3 from, Vector3 way, Vector3 middle, float size) {
        const Vector3 gap = middle - from;
        const float along = Vector3::Dot(gap, way);
        const Vector3 side = gap - way * along;
        const float inside = size * size - Vector3::Dot(side, side);
        if (inside < 0.0f || (along < 0.0f && Vector3::Dot(gap, gap) > size * size)) return std::nullopt;
        return std::max(along - std::sqrt(inside), 0.0f);
    }

    inline std::optional<Strike> FirstHit(Vector3 from, Vector3 way, const std::vector<Target>& targets, float reach) {
        constexpr float kHeadSize = 0.17f;
        constexpr float kBodySize = 0.2f;
        std::optional<Strike> first;
        const auto check = [&](const Target& target, Vector3 middle, float size, bool head) {
            const std::optional<float> far = HitBall(from, way, middle, size);
            if (far && *far <= reach && (!first || *far < first->far)) first = Strike{target.number, *far, head};
        };
        for (const Target& target : targets) {
            check(target, target.head, kHeadSize, true);
            for (const float below : {0.24f, 0.4f}) check(target, target.head - Vector3(0.0f, below, 0.0f), kBodySize, false);
        }
        return first;
    }

    inline Vector3 Scatter(Quaternion aim, float degrees, float around, float away) {
        const float angle = around * 6.2831853f;
        const float off = std::sqrt(away) * degrees;
        return Scene::Turn(aim * Scene::Euler(std::sin(angle) * off, std::cos(angle) * off, 0.0f), {0, 0, 1});
    }

    inline int SplashShare(float away, float reach) {
        if (away >= reach) return 0;
        return static_cast<int>(std::lround(100.0f * (1.0f - 0.75f * std::max(away, 0.0f) / reach)));
    }

    inline Vector3 FallSpeed(Vector3 look, float strafe, float drive, bool glide) {
        constexpr float kFree = 10.0f;
        constexpr float kDive = 6.0f;
        constexpr float kSoft = 4.0f;
        const float flat = std::sqrt(look.x * look.x + look.z * look.z);
        const Vector3 ahead = flat > 0.05f ? Vector3(look.x / flat, 0.0f, look.z / flat) : Vector3(0.0f, 0.0f, 0.0f);
        const Vector3 side(ahead.z, 0.0f, -ahead.x);
        const float dive = glide ? 0.0f : std::clamp(-look.y * 1.4f - 0.2f, 0.0f, 1.0f);
        const float most = (glide ? 8.0f : 14.0f) * (1.0f - 0.6f * dive);
        const float cruise = most * 0.45f;
        const float push = drive > 0.0f ? cruise + (most - cruise) * drive : cruise + (cruise + most * 0.5f) * drive;
        return ahead * push + side * (strafe * most * 0.8f) - Vector3(0.0f, glide ? kSoft : kFree + kDive * dive, 0.0f);
    }
}
