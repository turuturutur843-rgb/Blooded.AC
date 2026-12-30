#pragma once

#include "Core.hpp"
#include "Game.hpp"

#include <algorithm>
#include <cmath>

namespace BloodedVR::Game {
    inline const Vector3 kUp(0.0f, 1.0f, 0.0f);
    inline const Vector3 kDown(0.0f, -1.0f, 0.0f);

    inline Vector3 Flat(Vector3 value) {
        value.y = 0.0f;
        return value.sqrMagnitude() > 0.0001f ? Vector3::Normalize(value) : Vector3(0.0f, 0.0f, 0.0f);
    }

    inline Quaternion Spin(Vector3 axis, float radians) {
        const float half = std::sin(radians * 0.5f);
        return {axis.x * half, axis.y * half, axis.z * half, std::cos(radians * 0.5f)};
    }

    inline Vector3 BodyPosition() { return player->Body()->GetTransform()->GetPosition(); }
    inline Vector3 Velocity() { return player->Rigid()->GetVelocity(); }
    inline void SetVelocity(Vector3 value) { player->Rigid()->SetVelocity(value); }

    inline void AddVelocity(Vector3 change) {
        ::Rigidbody* body = player->Rigid();
        body->SetVelocity(body->GetVelocity() + change);
    }

    inline float Follow(float rate) { return 1.0f - std::exp(-rate * DeltaTime()); }
    inline bool Grip(bool left) { return left ? input.now.leftGrip : input.now.rightGrip; }
    inline ::Transform* Hand(bool left) { return left ? player->LeftHand() : player->RightHand(); }

    inline bool Grounded() {
        constexpr float kFloor = 1.0f;
        RaycastHit hit;
        if (FindWall(BodyPosition(), kDown, hit, kFloor)) return true;
        Vector3 normal;
        return player->Contact(true, normal) || player->Contact(false, normal);
    }
}
