#pragma once

#include "CarShape.hpp"
#include "Scene.hpp"

namespace BloodedVR::CarInterior {
    struct State {
        int kind = 0;
        Scene::Pose seat;
        Scene::Vector3 eyes{0, 0, 0};
        float height = 1.0f;
        float far = 0.4f;
        float low = 0.32f;
        float gas = 0.0f;
        float brake = 0.0f;
        float power = 0.0f;
        float spin = 0.0f;
        bool shifting = false;
        CarShape::Dial dial;
    };

    void Show(const State& state, double now, float seconds);
    void Hide();
}
