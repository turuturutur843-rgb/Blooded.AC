#pragma once

#include "Game.hpp"

namespace BloodedVR::Game {
    struct ItemShape {
        Vector3 axis{0.0f, 1.0f, 0.0f};
        float length = 0.3f;
        float scale = 1.0f;
    };

    ItemShape Measure(::Component* object);
    float LengthNow(::Component* object, const ItemShape& shape);
    void NoColliders(::Component* object);
    void Steer(::Rigidbody* body, Vector3 position, Quaternion rotation);
}
